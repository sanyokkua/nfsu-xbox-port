/*
 * mtl_render.m -- the Metal back end of the NV2A pushbuffer executor (see mtl_renderer.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 sanyokkua and contributors
 *
 * Written from a behaviour description of the NV2A state the executor hands over (register
 * file, raw batches, clears, flips), the public NV097 method layout and Apple's Metal
 * documentation. The shaders come from mtl_shadergen.c, programs and pipelines from
 * mtl_pipes.m, picture effects and pacing from nv2a_post.m.
 *
 * Threading: every entry point (clear, draw_raw, flip) runs on the executor's thread, one
 * at a time; everything here runs there too, except Metal's completion and presented
 * handlers (they touch only counters, under a lock or with atomics).
 *
 * Frames: three in flight. Each frame has a ring of shared memory for vertices, indices,
 * constants and texture data, a frame command buffer, and an upload command buffer that is
 * committed just before it: texture uploads, mip generation and the first clear of new
 * render targets go there, so they never split a render pass of the frame.
 *
 * Nothing on the draw path allocates or logs: first-time messages are noted and printed
 * at the flip; tables are fixed or grow only on a miss.
 */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "../kernel/nv2a_backend.h"
#include "mtl_pipes.h"
#include "mtl_renderer.h"
#include "mtl_shadergen.h"
#include "mtl_util.h"
#include "nv2a_frametime.h"
#include "nv2a_post.h"

#define LOG(...) fprintf(stderr, "  [MTL] " __VA_ARGS__)

/* ---- executor and kernel exports ---- */
extern uint8_t *nv2a_pb_reg_dirty(void);
extern ptrdiff_t xbox_GetMemoryOffset(void);
extern long long xbox_vblank_period_us(void);
extern void xbox_vblank_report(double secs, char *buf, size_t cap);

/* ---- option globals (the game's Options rows and the overlay write them) ---- */
__attribute__((weak)) volatile int nv2a_vk_scale_pct = 0;
__attribute__((weak)) volatile int nv2a_vk_cube_maps = 1;
__attribute__((weak)) volatile int nv2a_vk_fxaa = 1;
__attribute__((weak)) volatile int nv2a_vk_aniso = 16;
__attribute__((weak)) volatile int nv2a_vk_square = 1;
__attribute__((weak)) volatile float nfsu2_hud_visible = 1.0f;
__attribute__((weak)) volatile uint32_t nfsu2_movie_draws = 0;
volatile int nv2a_mtl_fps_overlay;
void (*nv2a_mtl_overlay_hook)(void *command_buffer, void *texture);

__attribute__((weak)) void *nv2a_mtl_host_layer(void) { return NULL; }
__attribute__((weak)) void nv2a_mtl_host_gate(void) {}

void nv2a_mtl_post_reload(void) { nv2a_post_reload(); }

/* ======================================================================
 * Settings (all read once, at start)
 * ====================================================================== */

static struct {
    int gl_trace, trace_left;
    int overlay_shot, invariant, dxt, tex_changes, cube, stencil_zero, zclamp_pixel, zcull;
    int zbias, zslope, atest_round, draw_stats, fps_log, fps_limit, surf_log, cube_early, mips;
    int title_nomip, probe, fill;
    long pass_trace;
    size_t tex_budget;
    char dump_prefix[512];
    int dump_every;
    double dump_at_secs;
    int dump_at_left;
    char dump_surf[512];
    char cache_path[1024];
} C;

static int env_on(const char *name, int dflt)
{
    const char *e = getenv(name);
    return e && *e ? e[0] != '0' : dflt;
}

static long env_long(const char *name, long dflt)
{
    const char *e = getenv(name);
    return e && *e ? strtol(e, NULL, 10) : dflt;
}

static void mkdirs(const char *path)
{
    char p[1024];
    snprintf(p, sizeof p, "%s", path);
    for (char *s = p + 1; *s; s++)
        if (*s == '/') {
            *s = 0;
            mkdir(p, 0755);
            *s = '/';
        }
    mkdir(p, 0755);
}

static void read_settings(void)
{
    const char *e;
    C.gl_trace = getenv("RECOMP_GL_TRACE") != NULL;
    C.trace_left = (int)env_long("RECOMP_MTL_TRACE", 0);
    C.overlay_shot = getenv("NFSU1_OVERLAY_SHOT") != NULL;
    C.invariant = env_on("RECOMP_MTL_INVARIANT", 1);
    C.dxt = env_on("RECOMP_GL_DXT", 1);
    C.tex_budget = (size_t)env_long("RECOMP_GL_TEX_MB", 256) << 20;
    C.tex_changes = env_long("RECOMP_TEX_CHANGES", 0) > 0;
    C.cube = env_on("RECOMP_VK_CUBE", 1);
    C.stencil_zero = env_on("RECOMP_MTL_STENCIL_ZERO", 1);
    C.zclamp_pixel = env_on("RECOMP_MTL_ZCLAMP_PIXEL", 1);
    C.zcull = env_on("RECOMP_MTL_ZCULL", 1);
    C.zbias = env_on("RECOMP_MTL_ZBIAS", 1);
    C.zslope = env_on("RECOMP_MTL_ZSLOPE", 1);
    C.atest_round = env_on("RECOMP_ATEST_ROUND", 1);
    C.draw_stats = env_on("RECOMP_DRAW_STATS", 0);
    C.pass_trace = env_long("RECOMP_PASS_TRACE", -1);
    C.fps_log = env_on("RECOMP_FPS_LOG", 0);
    C.fps_limit = (int)env_long("NFSU2_FPS_LIMIT", 0);
    if (C.fps_limit < 1 || C.fps_limit > 1000)
        C.fps_limit = 0;
    C.surf_log = (e = getenv("RECOMP_SURF_LOG")) && e[0] == '1';
    C.cube_early = env_on("RECOMP_MTL_CUBE_EARLY", 1);
    C.mips = env_on("RECOMP_VK_MIPS", 1);
    C.title_nomip = env_on("NFSU2_TITLE_NOMIP", 1);
    C.probe = env_on("RECOMP_MTL_PROBE", 0);
    C.fill = (e = getenv("NFSU2_SCREEN")) && !strcmp(e, "fill");
    if ((e = getenv("RECOMP_GL_DUMP")) && *e) {
        const char *comma = strchr(e, ',');
        size_t n = comma ? (size_t)(comma - e) : strlen(e);
        snprintf(C.dump_prefix, sizeof C.dump_prefix, "%.*s", (int)n, e);
        C.dump_every = comma ? atoi(comma + 1) : 60;
        if (C.dump_every <= 0)
            C.dump_every = 60;
    }
    if ((e = getenv("RECOMP_GL_DUMP_AT")) && *e) {
        const char *comma = strchr(e, ',');
        C.dump_at_secs = strtod(e, NULL);
        C.dump_at_left = comma ? atoi(comma + 1) : 8;
    }
    if ((e = getenv("RECOMP_GL_DUMP_SURF")))
        snprintf(C.dump_surf, sizeof C.dump_surf, "%s", e);
    e = getenv("RECOMP_PROG_CACHE");
    if (e && !strcmp(e, "0")) {
        C.cache_path[0] = 0;
    } else if (e && *e) {
        snprintf(C.cache_path, sizeof C.cache_path, "%s", e);
    } else {
        const char *x = getenv("XDG_CACHE_HOME"), *h = getenv("HOME");
        char dir[900];
        if (x && *x)
            snprintf(dir, sizeof dir, "%s", x);
        else
            snprintf(dir, sizeof dir, "%s/Library/Caches/NFS Underground", h ? h : "/tmp");
        mkdirs(dir);
        snprintf(C.cache_path, sizeof C.cache_path, "%s/nfsu1-metal-shaders.bin", dir);
    }
}

/* ======================================================================
 * Device, frames, ring
 * ====================================================================== */

#define SLOTS 3
#define RING_BYTES (32u << 20)

typedef struct {
    id<MTLBuffer> ring;             /* current allocation buffer */
    uint8_t *base;
    size_t off, cap;
    id<MTLBuffer> main_ring;
    id<MTLBuffer> extra[16];        /* overflow buffers of this frame, dropped when it comes round again */
    int nextra;
    pthread_mutex_t mu;
    int outstanding, closed;
} Slot;

static struct {
    int state;                      /* 0 not started, 1 ready, -1 off */
    int headless;
    id<MTLDevice> dev;
    id<MTLCommandQueue> q;
    CAMetalLayer *layer;
    MTLCompileOptions *copts;
    uint32_t maxdim;
    int bc;
    double scale;
    dispatch_semaphore_t inflight;
    Slot slot[SLOTS];
    int cur;
    id<MTLCommandBuffer> cb, up;
    id<MTLBlitCommandEncoder> blit, upblit;
    uint32_t serial;                /* bumps with every frame command buffer */
    uint32_t frame;
    int drawn;
    int presented;                  /* surface index, -1 none */
    const uint32_t *last_regs;
    long committed, completed;      /* atomics */
    /* fixed pipelines */
    id<MTLRenderPipelineState> copy, clear[2][2];    /* [colour writes][depth attachment] */
    id<MTLDepthStencilState> clear_ds[2][2];         /* [depth write][stencil replace] */
    id<MTLDepthStencilState> ds_none;
    id<MTLSamplerState> linear;
    id<MTLSamplerState> samplers[3 * 3 * 2 * 2 * 2 * 5];
    id<MTLTexture> dummy2d, dummycube, feedback;
    MTLRenderPassDescriptor *rpd;
    /* timing */
    double last_flip_ms, fps_window_start, hitch_window_start;
    uint32_t fps_frames, hitch_lines;
    double gpu_sum_ms, gpu_max_ms;  /* under gpu_mu */
    uint32_t gpu_count;
    pthread_mutex_t gpu_mu;
    double first_flip_ms;
    void (^frame_done[SLOTS])(id<MTLCommandBuffer>);
    void (^presented_handler)(id<MTLDrawable>);
} R = { .presented = -1, .gpu_mu = PTHREAD_MUTEX_INITIALIZER };

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

/* Deferred one-time and rare messages: noted on the draw path, printed at the flip. */
static struct {
    int fog_n, fog_printed;
    uint32_t fog[8][4];
    int wbuffer, wbuffer_logged;
    uint32_t wbuffer_ctl;
    int poly, poly_logged;
    float poly_scale, poly_bias, poly_target;
    int border_n, border_printed;
    uint32_t border[16][3];
    int partial_clear, partial_logged;
    uint32_t partial_mask;
    int ring_full, ring_logged;
    uint32_t tex_fail, surf_fail;
    /* probes (RECOMP_MTL_PROBE=1) */
    uint32_t modes_seen[4];
    uint32_t modes_logged[4];
    uint32_t partial_masks_seen;
    uint32_t partial_count;
    uint32_t fab_draws, fab_stencil;
    uint32_t surf_cpu_writes;
} N;

/* ---- statistics ---- */
static struct {
    uint32_t draws, calls, passes, split, nodepth;
    double load_mb, store_mb;
    uint32_t tex_uploads;
    double tex_mb, tex_ms;
} ST, ST_FRAME;

static void slot_done(int i, id<MTLCommandBuffer> cb, int frame_cb)
{
    Slot *s = &R.slot[i];
    if (cb.status == MTLCommandBufferStatusError) {
        static int shown;
        if (__atomic_fetch_add(&shown, 1, __ATOMIC_RELAXED) < 10)
            LOG("command buffer failed: %s\n", cb.error.localizedDescription.UTF8String);
    }
    if (frame_cb) {
        double gs = cb.GPUStartTime, ge = cb.GPUEndTime;
        if (C.fps_log && ge > gs && gs > 0) {
            nv2a_ft_gpu_done(gs, ge);
            pthread_mutex_lock(&R.gpu_mu);
            R.gpu_sum_ms += (ge - gs) * 1e3;
            if ((ge - gs) * 1e3 > R.gpu_max_ms)
                R.gpu_max_ms = (ge - gs) * 1e3;
            R.gpu_count++;
            pthread_mutex_unlock(&R.gpu_mu);
        }
    }
    __atomic_add_fetch(&R.completed, 1, __ATOMIC_RELEASE);
    pthread_mutex_lock(&s->mu);
    if (--s->outstanding == 0 && s->closed) {
        s->closed = 0;
        pthread_mutex_unlock(&s->mu);
        dispatch_semaphore_signal(R.inflight);
        return;
    }
    pthread_mutex_unlock(&s->mu);
}

static void (^s_upload_done[SLOTS])(id<MTLCommandBuffer>);

static void commit(id<MTLCommandBuffer> cb, int final, int frame_cb)
{
    Slot *s = &R.slot[R.cur];
    pthread_mutex_lock(&s->mu);
    s->outstanding++;
    if (final)
        s->closed = 1;
    pthread_mutex_unlock(&s->mu);
    [cb addCompletedHandler:frame_cb ? R.frame_done[R.cur] : s_upload_done[R.cur]];
    __atomic_add_fetch(&R.committed, 1, __ATOMIC_RELEASE);
    [cb commit];
}

static void begin_frame(void)
{
    Slot *s;
    dispatch_semaphore_wait(R.inflight, DISPATCH_TIME_FOREVER);
    R.cur = (R.cur + 1) % SLOTS;
    s = &R.slot[R.cur];
    for (int i = 0; i < s->nextra; i++)
        s->extra[i] = nil;
    s->nextra = 0;
    s->ring = s->main_ring;
    s->base = s->ring.contents;
    s->cap = RING_BYTES;
    s->off = 0;
    R.cb = [R.q commandBuffer];
    R.serial++;
}

/* Room in the frame's memory; never waits: a full ring continues in a new buffer. */
static void *ring_alloc(size_t n, size_t align, id<MTLBuffer> __strong *buf, NSUInteger *off)
{
    Slot *s = &R.slot[R.cur];
    size_t at = (s->off + align - 1) & ~(align - 1);
    if (at + n > s->cap) {
        size_t cap = n > RING_BYTES ? n : RING_BYTES;
        id<MTLBuffer> b = s->nextra < 16 ? [R.dev newBufferWithLength:cap options:MTLResourceStorageModeShared |
                                                                                 MTLResourceCPUCacheModeWriteCombined]
                                         : nil;
        if (!b)
            return NULL;
        s->extra[s->nextra++] = b;
        s->ring = b;
        s->base = b.contents;
        s->cap = cap;
        at = 0;
        N.ring_full = 1;
    }
    s->off = at + n;
    *buf = s->ring;
    *off = at;
    return s->base + at;
}

/* ======================================================================
 * Encoders
 * ====================================================================== */

static struct {
    id<MTLRenderCommandEncoder> enc;
    int surf, depth;                     /* the open pass's target */
    void *pso, *ds;
    int cull, wind;
    uint32_t sref;
    float bias[3], blendc[4];
    MTLScissorRect sc;
    int sc_set;
    NvsgVertexUniforms vu;
    NvsgFragmentUniforms fu;
    int vu_set, fu_set;
    void *tex[4], *smp[4];
    void *cbuf;
    NSUInteger coff;
} E = { .surf = -1, .depth = -1 };

static void end_blit(void)
{
    if (R.blit) {
        [R.blit endEncoding];
        R.blit = nil;
    }
}

static void end_pass(void)
{
    if (E.enc) {
        [E.enc endEncoding];
        E.enc = nil;
    }
    E.surf = E.depth = -1;
}

static id<MTLBlitCommandEncoder> frame_blit(void)
{
    if (E.enc) {
        end_pass();
        ST.split++;
    }
    if (!R.blit)
        R.blit = [R.cb blitCommandEncoder];
    return R.blit;
}

static id<MTLBlitCommandEncoder> upload_blit(void)
{
    if (!R.up)
        R.up = [R.q commandBuffer];
    if (!R.upblit)
        R.upblit = [R.up blitCommandEncoder];
    return R.upblit;
}

static void upload_end_blit(void)
{
    if (R.upblit) {
        [R.upblit endEncoding];
        R.upblit = nil;
    }
}

/* An empty pass that clears tex in the upload command buffer (before the frame's work). */
static void upload_clear(id<MTLTexture> tex, MTLClearColor c, int depth)
{
    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    if (!R.up)
        R.up = [R.q commandBuffer];
    upload_end_blit();
    if (depth) {
        rp.depthAttachment.texture = tex;
        rp.depthAttachment.loadAction = MTLLoadActionClear;
        rp.depthAttachment.clearDepth = 1.0;
        rp.depthAttachment.storeAction = MTLStoreActionStore;
        rp.stencilAttachment.texture = tex;
        rp.stencilAttachment.loadAction = MTLLoadActionClear;
        rp.stencilAttachment.clearStencil = 0;
        rp.stencilAttachment.storeAction = MTLStoreActionStore;
        [[R.up renderCommandEncoderWithDescriptor:rp] endEncoding];
        return;
    }
    for (NSUInteger slice = 0; slice < (tex.textureType == MTLTextureTypeCube ? 6u : 1u); slice++) {
        rp.colorAttachments[0].texture = tex;
        rp.colorAttachments[0].slice = slice;
        rp.colorAttachments[0].loadAction = MTLLoadActionClear;
        rp.colorAttachments[0].clearColor = c;
        rp.colorAttachments[0].storeAction = MTLStoreActionStore;
        [[R.up renderCommandEncoderWithDescriptor:rp] endEncoding];
    }
}

static id<MTLTexture> make_tex(MTLPixelFormat f, uint32_t w, uint32_t h, MTLTextureUsage usage)
{
    MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f width:w height:h mipmapped:NO];
    d.usage = usage;
    d.storageMode = MTLStorageModePrivate;
    return [R.dev newTextureWithDescriptor:d];
}

/* Draw src (uv rectangle) over vp of dst slice: plain copy, or the present variants. */
enum { COPY_PLAIN, COPY_PRESENT, COPY_FXAA };
static void copy_quad(id<MTLTexture> src, id<MTLTexture> dst, NSUInteger slice, const float uv[4], MTLViewport vp,
                      int clear, int variant)
{
    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    id<MTLRenderCommandEncoder> e;
    end_pass();
    end_blit();
    rp.colorAttachments[0].texture = dst;
    rp.colorAttachments[0].slice = slice;
    rp.colorAttachments[0].loadAction = clear ? MTLLoadActionClear : MTLLoadActionLoad;
    rp.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    e = [R.cb renderCommandEncoderWithDescriptor:rp];
    if (src) {
        [e setViewport:vp];
        [e setRenderPipelineState:R.copy];
        if (variant != COPY_PLAIN)
            nv2a_post_bind_copy(e, variant == COPY_FXAA);
        [e setVertexBytes:uv length:16 atIndex:0];
        [e setFragmentTexture:src atIndex:0];
        [e setFragmentSamplerState:R.linear atIndex:0];
        [e drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
    }
    [e endEncoding];
}

/* ======================================================================
 * Surfaces and depth buffers
 * ====================================================================== */

#define MAX_SURF 32
#define MAX_DEPTH 16

typedef struct {
    int live;
    uint32_t va, tw, th, pw, ph, aa_x, aa_y;      /* th: the height the texture was made for */
    uint32_t gen, last_frame;
    id<MTLTexture> tex;
} Surf;

typedef struct {
    int live;
    uint32_t va, pw, ph, last_frame;
    id<MTLTexture> tex;
} Depth;

static Surf s_surf[MAX_SURF];
static Depth s_depth[MAX_DEPTH];

static int surf_find(uint32_t va)
{
    for (int i = 0; i < MAX_SURF; i++)
        if (s_surf[i].live && s_surf[i].va == va)
            return i;
    return -1;
}

static void stored_size(uint32_t w, uint32_t h, uint32_t *pw, uint32_t *ph)
{
    nv2a_post_surface_dims(w, h, R.scale, R.maxdim, pw, ph);
}

/* The colour surface a draw or clear targets; -1 if there is none. */
static int surf_target(const Nv2aSurface *s, uint32_t va)
{
    uint32_t w, h;
    int i, victim = -1;
    if (!va || !s->bytes_per_pixel)
        return -1;
    w = s->pitch ? s->pitch / s->bytes_per_pixel : s->width;
    if (w < s->clip_x + s->width)
        w = s->clip_x + s->width;
    h = s->clip_y + s->height;
    if (!w || !h || w > 4096 || h > 4096)
        return -1;
    i = surf_find(va);
    if (i >= 0 && s_surf[i].tw == w && s_surf[i].th >= h) {
        s_surf[i].aa_x = s->aa_sx ? s->aa_sx : 1;
        s_surf[i].aa_y = s->aa_sy ? s->aa_sy : 1;
        s_surf[i].last_frame = R.frame;
        return i;
    }
    if (i < 0) {
        for (int k = 0; k < MAX_SURF; k++) {
            if (!s_surf[k].live) {
                victim = k;
                break;
            }
            if (victim < 0 || s_surf[k].last_frame < s_surf[victim].last_frame)
                victim = k;
        }
        i = victim;
    }
    if (E.surf == i)
        end_pass();
    {
        Surf *sf = &s_surf[i];
        uint32_t pw, ph;
        stored_size(w, h, &pw, &ph);
        sf->live = 1;
        sf->va = va;
        sf->tw = w;
        sf->th = h;
        sf->pw = pw;
        sf->ph = ph;
        sf->aa_x = s->aa_sx ? s->aa_sx : 1;
        sf->aa_y = s->aa_sy ? s->aa_sy : 1;
        sf->gen++;
        sf->last_frame = R.frame;
        if (C.surf_log) {
            static int logged;
            if (logged++ < 200)
                fprintf(stderr, "[surf] frame %u: 0x%08X %ux%u -> %ux%u\n", R.frame, va, w, h, pw, ph);
        }
        sf->tex = make_tex(MTLPixelFormatBGRA8Unorm, pw, ph, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
        if (!sf->tex) {
            LOG("surface 0x%08X %ux%u: texture creation failed\n", va, pw, ph);
            sf->live = 0;
            return -1;
        }
        if (C.gl_trace)
            LOG("surface 0x%08X %ux%u -> %ux%u\n", va, w, h, pw, ph);
        upload_clear(sf->tex, MTLClearColorMake(0, 0, 0, 1), 0);
    }
    return i;
}

static int depth_for(uint32_t va, const Surf *sf)
{
    int victim = -1;
    if (!va)
        return -1;
    for (int i = 0; i < MAX_DEPTH; i++)
        if (s_depth[i].live && s_depth[i].va == va && s_depth[i].pw == sf->pw && s_depth[i].ph == sf->ph) {
            s_depth[i].last_frame = R.frame;
            return i;
        }
    for (int k = 0; k < MAX_DEPTH; k++) {
        if (!s_depth[k].live) {
            victim = k;
            break;
        }
        if (victim < 0 || s_depth[k].last_frame < s_depth[victim].last_frame)
            victim = k;
    }
    if (E.depth == victim)
        end_pass();
    {
        Depth *d = &s_depth[victim];
        d->live = 1;
        d->va = va;
        d->pw = sf->pw;
        d->ph = sf->ph;
        d->last_frame = R.frame;
        d->tex = make_tex(MTLPixelFormatDepth32Float_Stencil8, sf->pw, sf->ph,
                          MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
        if (!d->tex) {
            LOG("depth 0x%08X %ux%u: texture creation failed\n", va, sf->pw, sf->ph);
            d->live = 0;
            return -1;
        }
        if (C.gl_trace)
            LOG("depth 0x%08X %ux%u\n", va, sf->pw, sf->ph);
        upload_clear(d->tex, MTLClearColorMake(0, 0, 0, 0), 1);
    }
    return victim;
}

/* ======================================================================
 * Cube maps assembled from render targets
 * ====================================================================== */

#define MAX_RT_CUBE 4
typedef struct {
    int live;
    uint32_t va, w, h, stride, side, last_frame;
    id<MTLTexture> tex;
    int face_surf[6];
    uint32_t face_gen[6], face_va[6];
} RtCube;
static RtCube s_cube[MAX_RT_CUBE];

static void cube_face_copy(RtCube *c, int f, int si)
{
    static const float whole[4] = { 0, 0, 1, 1 };
    Surf *s = &s_surf[si];
    MTLViewport vp = { 0, 0, c->side, c->side, 0, 1 };
    copy_quad(s->tex, c->tex, (NSUInteger)f, whole, vp, 0, COPY_PLAIN);
    c->face_surf[f] = si;
    c->face_gen[f] = s->gen;
    c->face_va[f] = s->va;
}

/* A pass on surface si ended and the next targets another surface: copy its cube faces now. */
static void cube_refresh_early(int si)
{
    for (int k = 0; k < MAX_RT_CUBE; k++) {
        RtCube *c = &s_cube[k];
        if (!c->live)
            continue;
        for (int f = 0; f < 6; f++)
            if (c->face_surf[f] == si && c->face_va[f] == s_surf[si].va && c->face_gen[f] != s_surf[si].gen)
                cube_face_copy(c, f, si);
    }
}

static id<MTLTexture> rt_cube(uint32_t va, uint32_t w, uint32_t h, uint32_t stride)
{
    int faces[6], any = 0, k, pick = -1;
    uint32_t side = 0;
    RtCube *c;
    for (int f = 0; f < 6; f++) {
        faces[f] = surf_find(va + (uint32_t)f * stride);
        if (faces[f] >= 0) {
            any = 1;
            if (s_surf[faces[f]].pw > side)
                side = s_surf[faces[f]].pw;
        }
    }
    if (!any)
        return nil;
    for (k = 0; k < MAX_RT_CUBE; k++)
        if (s_cube[k].live && s_cube[k].va == va && s_cube[k].w == w && s_cube[k].h == h &&
            s_cube[k].stride == stride && s_cube[k].side == side)
            break;
    if (k == MAX_RT_CUBE) {
        for (k = 0; k < MAX_RT_CUBE; k++) {
            if (!s_cube[k].live) {
                pick = k;
                break;
            }
            if (pick < 0 || s_cube[k].last_frame < s_cube[pick].last_frame)
                pick = k;
        }
        k = pick;
        c = &s_cube[k];
        {
            MTLTextureDescriptor *d = [MTLTextureDescriptor textureCubeDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                            size:side mipmapped:NO];
            d.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
            d.storageMode = MTLStorageModePrivate;
            c->tex = [R.dev newTextureWithDescriptor:d];
        }
        if (!c->tex) {
            c->live = 0;
            return nil;
        }
        if (C.gl_trace)
            LOG("cube 0x%08X %ux%u stride %u side %u\n", va, w, h, stride, side);
        c->live = 1;
        c->va = va;
        c->w = w;
        c->h = h;
        c->stride = stride;
        c->side = side;
        for (int f = 0; f < 6; f++) {
            c->face_surf[f] = -1;
            c->face_gen[f] = c->face_va[f] = 0;
        }
        upload_clear(c->tex, MTLClearColorMake(0, 0, 0, 0), 0);
    }
    c = &s_cube[k];
    c->last_frame = R.frame;
    for (int f = 0; f < 6; f++) {
        int si = faces[f];
        if (si < 0)
            continue;
        if (c->face_surf[f] != si || c->face_gen[f] != s_surf[si].gen || c->face_va[f] != s_surf[si].va)
            cube_face_copy(c, f, si);
    }
    return c->tex;
}

/* ======================================================================
 * Texture cache
 * ====================================================================== */

#define TEX_MAX 2048
#define TEX_BUCKETS 4096

typedef struct {
    int used;
    uint32_t va, color, w, h, stride, levels;      /* key */
    uint32_t pitch, pal_va, pal_n;
    uint32_t hash, checked_frame, last_frame;
    size_t bytes;
    int cube;
    int prev, next, hnext;                          /* LRU list, bucket chain */
    id<MTLTexture> tex;
} TexEnt;

static TexEnt s_tex[TEX_MAX];
static int s_bucket[TEX_BUCKETS];
static int s_lru_head = -1, s_lru_tail = -1, s_tex_free_hint;
static size_t s_tex_bytes;

static uint32_t tex_key_hash(uint32_t va, uint32_t color, uint32_t w, uint32_t h, uint32_t stride, uint32_t levels)
{
    uint32_t k = va * 2654435761u ^ (color << 24) ^ (w * 40503u) ^ (h * 9973u) ^ (stride * 31u) ^ levels;
    return (k ^ (k >> 15)) & (TEX_BUCKETS - 1);
}

static void lru_unlink(int i)
{
    TexEnt *t = &s_tex[i];
    if (t->prev >= 0) s_tex[t->prev].next = t->next; else s_lru_head = t->next;
    if (t->next >= 0) s_tex[t->next].prev = t->prev; else s_lru_tail = t->prev;
    t->prev = t->next = -1;
}

static void lru_front(int i)
{
    TexEnt *t = &s_tex[i];
    t->prev = -1;
    t->next = s_lru_head;
    if (s_lru_head >= 0)
        s_tex[s_lru_head].prev = i;
    s_lru_head = i;
    if (s_lru_tail < 0)
        s_lru_tail = i;
}

static void tex_free(int i)
{
    TexEnt *t = &s_tex[i];
    uint32_t b = tex_key_hash(t->va, t->color, t->w, t->h, t->stride, t->levels);
    int *p = &s_bucket[b];
    while (*p >= 0 && *p != i)
        p = &s_tex[*p].hnext;
    if (*p == i)
        *p = t->hnext;
    lru_unlink(i);
    s_tex_bytes -= t->bytes;
    t->tex = nil;
    t->used = 0;
}

static void tex_budget(int keep)
{
    int i = s_lru_tail;
    while (s_tex_bytes > C.tex_budget && i >= 0) {
        int prev = s_tex[i].prev;
        if (i != keep && s_tex[i].last_frame != R.frame)
            tex_free(i);
        i = prev;
    }
}

static void tex_init_tables(void)
{
    for (int i = 0; i < TEX_BUCKETS; i++)
        s_bucket[i] = -1;
    for (int i = 0; i < TEX_MAX; i++)
        s_tex[i].prev = s_tex[i].next = s_tex[i].hnext = -1;
}

static const uint8_t *guest(uint32_t va)
{
    return (const uint8_t *)xbox_GetMemoryOffset() + va;
}

/* Bytes the change check looks at, and their hash. */
static uint32_t tex_hash(const TexEnt *t)
{
    const uint8_t *p = guest(t->va);
    size_t n;
    uint32_t h;
    if (t->cube)
        n = (size_t)t->stride * 6;
    else if (mu_tex_is_linear(t->color))
        n = (size_t)t->pitch * t->h;
    else {
        uint32_t w = t->w, hh = t->h;
        n = 0;
        for (uint32_t l = 0; l < (mu_tex_dxt_block(t->color) ? t->levels : 1); l++) {
            n += mu_tex_level_bytes(t->color, w, hh);
            w = w > 1 ? w / 2 : 1;
            hh = hh > 1 ? hh / 2 : 1;
        }
    }
    if (t->color == 0x0B && !t->cube)
        h = mu_hash_full(p, n);              /* palette pictures change a few bytes at a time */
    else
        h = mu_hash_sampled(p, n);
    if (t->color == 0x0B && t->pal_va)
        h ^= mu_hash_sampled(guest(t->pal_va), 1024) * 31u;
    return h;
}

/* Decode one face / level-0 image of t at guest address va into BGRA8 rows at dst. */
static int tex_decode(const TexEnt *t, uint32_t va, uint32_t *dst)
{
    const uint8_t *src = guest(va);
    switch (t->color) {
    case 0x06:
    case 0x07:
        mu_unswizzle32(dst, src, t->w, t->h, t->color == 0x07);
        return 1;
    case 0x0B:
        if (!t->pal_va)
            return 0;
        {
            uint32_t pal[256];
            memcpy(pal, guest(t->pal_va), t->pal_n * 4u);
            mu_unswizzle_p8(dst, src, t->w, t->h, pal, t->pal_n);
        }
        return 1;
    default: {
        Nv2aTexture nt = { va, t->w, t->h, t->pitch, t->color, 1, 1 };
        return nv2a_backend_decode_texture(&nt, dst);
    }
    }
}

static void tex_upload(TexEnt *t)
{
    double t0 = now_ms();
    uint32_t blk = mu_tex_dxt_block(t->color);
    int faces = t->cube ? 6 : 1;
    id<MTLBlitCommandEncoder> bl = upload_blit();
    size_t total = 0;

    for (int f = 0; f < faces; f++) {
        uint32_t va = t->va + (uint32_t)f * t->stride;
        if (blk && R.bc) {
            uint32_t w = t->w, h = t->h;
            const uint8_t *src = guest(va);
            for (uint32_t l = 0; l < t->levels; l++) {
                size_t row = (size_t)((w + 3) / 4) * blk, n = row * ((h + 3) / 4);
                id<MTLBuffer> buf;
                NSUInteger off;
                uint8_t *dst = ring_alloc(n, 16, &buf, &off);
                if (!dst)
                    return;
                memcpy(dst, src, n);
                [bl copyFromBuffer:buf sourceOffset:off sourceBytesPerRow:row sourceBytesPerImage:n
                        sourceSize:MTLSizeMake(w, h, 1) toTexture:t->tex destinationSlice:(NSUInteger)f
                  destinationLevel:l destinationOrigin:MTLOriginMake(0, 0, 0)];
                src += n;
                total += n;
                w = w > 1 ? w / 2 : 1;
                h = h > 1 ? h / 2 : 1;
            }
            continue;
        }
        {
            size_t row, n;
            id<MTLBuffer> buf;
            NSUInteger off;
            uint8_t *dst;
            if (t->color == 0x12 && t->pitch % 4 == 0 && t->pitch >= t->w * 4) {
                row = t->pitch;                          /* movies: as stored */
                n = row * t->h;
                if (!(dst = ring_alloc(n, 16, &buf, &off)))
                    return;
                memcpy(dst, guest(va), n);
            } else {
                row = (size_t)t->w * 4;
                n = row * t->h;
                if (!(dst = ring_alloc(n, 16, &buf, &off)))
                    return;
                if (!tex_decode(t, va, (uint32_t *)dst)) {
                    for (size_t i = 0; i < (size_t)t->w * t->h; i++)
                        ((uint32_t *)dst)[i] = 0xFFFF00FFu;
                    if (C.gl_trace)
                        LOG("texture 0x%08X format 0x%02X not decodable\n", t->va, t->color);
                }
            }
            [bl copyFromBuffer:buf sourceOffset:off sourceBytesPerRow:row sourceBytesPerImage:n
                    sourceSize:MTLSizeMake(t->w, t->h, 1) toTexture:t->tex destinationSlice:(NSUInteger)f
              destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
            total += n;
        }
    }
    if (t->levels > 1 && !t->cube && !(blk && R.bc))
        [bl generateMipmapsForTexture:t->tex];
    ST_FRAME.tex_uploads++;
    ST_FRAME.tex_mb += total / 1048576.0;
    ST_FRAME.tex_ms += now_ms() - t0;
}

static id<MTLTexture> tex_get(uint32_t va, uint32_t color, uint32_t w, uint32_t h, uint32_t stride, uint32_t levels,
                              uint32_t pitch, uint32_t pal_va, uint32_t pal_n, int cube)
{
    uint32_t b = tex_key_hash(va, color, w, h, stride, levels);
    int i;
    TexEnt *t;
    for (i = s_bucket[b]; i >= 0; i = s_tex[i].hnext) {
        t = &s_tex[i];
        if (t->va == va && t->color == color && t->w == w && t->h == h && t->stride == stride && t->levels == levels)
            break;
    }
    if (i >= 0 && (s_tex[i].pitch != pitch || s_tex[i].cube != cube)) {
        tex_free(i);
        i = -1;
    }
    if (i >= 0) {
        t = &s_tex[i];
        t->pal_va = pal_va;
        t->pal_n = pal_n;
        if (t->checked_frame != R.frame) {
            uint32_t hh = tex_hash(t);
            t->checked_frame = R.frame;
            if (hh != t->hash) {
                t->hash = hh;
                if (C.tex_changes)
                    fprintf(stderr, "[tex] frame %u: %08X format %02X %ux%u changed\n", R.frame, va, color, w, h);
                tex_upload(t);
            }
        }
        if (t->last_frame != R.frame) {
            t->last_frame = R.frame;
            lru_unlink(i);
            lru_front(i);
        }
        return t->tex;
    }
    /* new entry: a free slot, else the least recently used */
    for (int k = 0; k < TEX_MAX && i < 0; k++) {
        int j = (s_tex_free_hint + k) % TEX_MAX;
        if (!s_tex[j].used)
            i = j;
    }
    if (i < 0) {
        i = s_lru_tail;
        tex_free(i);
    }
    s_tex_free_hint = (i + 1) % TEX_MAX;
    t = &s_tex[i];
    t->used = 1;
    t->va = va;
    t->color = color;
    t->w = w;
    t->h = h;
    t->stride = stride;
    t->levels = levels;
    t->pitch = pitch;
    t->pal_va = pal_va;
    t->pal_n = pal_n;
    t->cube = cube;
    t->checked_frame = t->last_frame = R.frame;
    {
        uint32_t blk = mu_tex_dxt_block(color);
        MTLPixelFormat pf = (blk && R.bc) ? (color == 0x0C ? MTLPixelFormatBC1_RGBA : color == 0x0E ? MTLPixelFormatBC2_RGBA
                                                                                             : MTLPixelFormatBC3_RGBA)
                                          : MTLPixelFormatBGRA8Unorm;
        MTLTextureDescriptor *d = cube ? [MTLTextureDescriptor textureCubeDescriptorWithPixelFormat:pf size:w mipmapped:NO]
                                       : [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:pf width:w height:h
                                                                                         mipmapped:NO];
        d.mipmapLevelCount = levels;
        d.usage = MTLTextureUsageShaderRead | (levels > 1 && !(blk && R.bc) ? MTLTextureUsageRenderTarget : 0);
        d.storageMode = MTLStorageModePrivate;
        t->tex = [R.dev newTextureWithDescriptor:d];
        t->bytes = (blk && R.bc) ? mu_tex_level_bytes(color, w, h) : (size_t)w * h * 4;
        if (levels > 1)
            t->bytes += t->bytes / 3;
        if (cube)
            t->bytes *= 6;
        if (C.gl_trace)
            LOG("texture 0x%08X format 0x%02X %ux%u levels %u%s\n", va, color, w, h, levels, cube ? " cube" : "");
    }
    t->hnext = s_bucket[b];
    s_bucket[b] = i;
    lru_front(i);
    s_tex_bytes += t->bytes;
    if (!t->tex) {
        N.tex_fail++;
        tex_free(i);
        return nil;
    }
    t->hash = tex_hash(t);
    tex_upload(t);
    tex_budget(i);
    return t->tex;
}

/* ======================================================================
 * Samplers and depth-stencil states
 * ====================================================================== */

static int wrap_index(uint32_t m)
{
    return m == 2 ? 1 : (m == 3 || m == 4 || m == 5) ? 2 : 0;
}

static id<MTLSamplerState> sampler(int u, int v, int mag_near, int min_near, int mip, int aniso_ix)
{
    int idx = ((((u * 3 + v) * 2 + mag_near) * 2 + min_near) * 2 + mip) * 5 + aniso_ix;
    if (!R.samplers[idx]) {
        static const MTLSamplerAddressMode modes[3] = { MTLSamplerAddressModeRepeat, MTLSamplerAddressModeMirrorRepeat,
                                                         MTLSamplerAddressModeClampToEdge };
        MTLSamplerDescriptor *d = [MTLSamplerDescriptor new];
        d.sAddressMode = modes[u];
        d.tAddressMode = modes[v];
        d.rAddressMode = MTLSamplerAddressModeRepeat;
        d.magFilter = mag_near ? MTLSamplerMinMagFilterNearest : MTLSamplerMinMagFilterLinear;
        d.minFilter = min_near ? MTLSamplerMinMagFilterNearest : MTLSamplerMinMagFilterLinear;
        d.mipFilter = mip ? MTLSamplerMipFilterLinear : MTLSamplerMipFilterNotMipmapped;
        d.maxAnisotropy = (NSUInteger)1 << aniso_ix;
        R.samplers[idx] = [R.dev newSamplerStateWithDescriptor:d];
    }
    return R.samplers[idx];
}

#define DS_MAX 1024
static struct {
    uint64_t key[DS_MAX];
    id<MTLDepthStencilState> st[DS_MAX];
    int n;
} DSC;

static MTLCompareFunction compare_fn(uint32_t v, MTLCompareFunction dflt)
{
    return v >= 0x200 && v <= 0x207 ? (MTLCompareFunction)(v - 0x200) : dflt;
}

static MTLStencilOperation stencil_op(uint32_t v)
{
    switch (v) {
    case 0: return C.stencil_zero ? MTLStencilOperationZero : MTLStencilOperationKeep;
    case 0x1E01: return MTLStencilOperationReplace;
    case 0x1E02: return MTLStencilOperationIncrementClamp;
    case 0x1E03: return MTLStencilOperationDecrementClamp;
    case 0x150A: return MTLStencilOperationInvert;
    case 0x8507: return MTLStencilOperationIncrementWrap;
    case 0x8508: return MTLStencilOperationDecrementWrap;
    default: return MTLStencilOperationKeep;
    }
}

static int stencil_op_code(uint32_t v)
{
    return (int)stencil_op(v);
}

static id<MTLDepthStencilState> depth_state(const uint32_t *regs)
{
    int test = regs[0x30C / 4] != 0, write = test && regs[0x35C / 4] != 0;
    int st = regs[0x32C / 4] != 0;
    uint64_t key = (uint64_t)test | (uint64_t)write << 1 | (uint64_t)compare_fn(regs[0x354 / 4], MTLCompareFunctionLessEqual) << 2;
    int i;
    if (st)
        key |= 1ull << 5 | (uint64_t)compare_fn(regs[0x364 / 4], MTLCompareFunctionAlways) << 6 |
               (uint64_t)(regs[0x36C / 4] & 0xFF) << 9 | (uint64_t)(regs[0x360 / 4] & 0xFF) << 17 |
               (uint64_t)stencil_op_code(regs[0x370 / 4]) << 25 | (uint64_t)stencil_op_code(regs[0x374 / 4]) << 28 |
               (uint64_t)stencil_op_code(regs[0x378 / 4]) << 31;
    for (i = (int)((key * 0x9E3779B97F4A7C15ull) >> 54) & (DS_MAX - 1); DSC.st[i]; i = (i + 1) & (DS_MAX - 1))
        if (DSC.key[i] == key)
            return DSC.st[i];
    {
        MTLDepthStencilDescriptor *d = [MTLDepthStencilDescriptor new];
        id<MTLDepthStencilState> s;
        d.depthCompareFunction = test ? compare_fn(regs[0x354 / 4], MTLCompareFunctionLessEqual) : MTLCompareFunctionAlways;
        d.depthWriteEnabled = write;
        if (st) {
            MTLStencilDescriptor *sd = [MTLStencilDescriptor new];
            sd.stencilCompareFunction = compare_fn(regs[0x364 / 4], MTLCompareFunctionAlways);
            sd.readMask = regs[0x36C / 4] & 0xFF;
            sd.writeMask = regs[0x360 / 4] & 0xFF;
            sd.stencilFailureOperation = stencil_op(regs[0x370 / 4]);
            sd.depthFailureOperation = stencil_op(regs[0x374 / 4]);
            sd.depthStencilPassOperation = stencil_op(regs[0x378 / 4]);
            d.frontFaceStencil = sd;
            d.backFaceStencil = sd;
        }
        s = [R.dev newDepthStencilStateWithDescriptor:d];
        if (DSC.n < DS_MAX / 2) {
            DSC.key[i] = key;
            DSC.st[i] = s;
            DSC.n++;
        }
        return s;
    }
}

/* ======================================================================
 * Render passes
 * ====================================================================== */

static void pass_stats(int si, int di)
{
    double px = (double)s_surf[si].pw * s_surf[si].ph;
    ST.passes++;
    if (di < 0)
        ST.nodepth++;
    ST.load_mb += px * (di >= 0 ? 9 : 4) / 1048576.0;
    ST.store_mb += px * (di >= 0 ? 9 : 4) / 1048576.0;
    if (C.pass_trace >= 0 && (R.frame == (uint32_t)C.pass_trace || R.frame == (uint32_t)C.pass_trace + 1))
        fprintf(stderr, "[pass] f%u surf %08X %ux%u -> %ux%u depth %08X %ux%u\n", R.frame, s_surf[si].va,
                s_surf[si].tw, s_surf[si].th, s_surf[si].pw, s_surf[si].ph, di >= 0 ? s_depth[di].va : 0,
                di >= 0 ? s_depth[di].pw : 0, di >= 0 ? s_depth[di].ph : 0);
}

static void forget_encoder_state(void)
{
    E.pso = E.ds = NULL;
    E.cull = E.wind = -1;
    E.sref = 0xFFFFFFFFu;
    E.bias[0] = E.bias[1] = E.bias[2] = NAN;
    E.blendc[0] = NAN;
    E.sc_set = 0;
    E.vu_set = E.fu_set = 0;
    for (int i = 0; i < 4; i++)
        E.tex[i] = E.smp[i] = NULL;
    E.cbuf = NULL;
}

/* Open (or keep) the render pass on surface si with depth buffer di. clear: load-action
 * clears (flags: 0x1 depth, 0x2 stencil, 0xF0 colour). */
static void begin_pass(int si, int di, uint32_t clear, MTLClearColor cc, double cd, uint32_t cs)
{
    Surf *s = &s_surf[si];
    MTLRenderPassDescriptor *rp = R.rpd;
    if (E.enc && E.surf == si && E.depth == di && !clear)
        return;
    if (E.enc) {
        int prev = E.surf;
        end_pass();
        if (prev != si && C.cube_early && prev >= 0)
            cube_refresh_early(prev);
    }
    end_blit();
    rp.colorAttachments[0].texture = s->tex;
    rp.colorAttachments[0].loadAction = (clear & 0xF0) ? MTLLoadActionClear : MTLLoadActionLoad;
    rp.colorAttachments[0].clearColor = cc;
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    if (di >= 0) {
        rp.depthAttachment.texture = s_depth[di].tex;
        rp.depthAttachment.loadAction = (clear & 1) ? MTLLoadActionClear : MTLLoadActionLoad;
        rp.depthAttachment.clearDepth = cd;
        rp.depthAttachment.storeAction = MTLStoreActionStore;
        rp.stencilAttachment.texture = s_depth[di].tex;
        rp.stencilAttachment.loadAction = (clear & 2) ? MTLLoadActionClear : MTLLoadActionLoad;
        rp.stencilAttachment.clearStencil = cs;
        rp.stencilAttachment.storeAction = MTLStoreActionStore;
    } else {
        rp.depthAttachment.texture = nil;
        rp.stencilAttachment.texture = nil;
    }
    E.enc = [R.cb renderCommandEncoderWithDescriptor:rp];
    E.surf = si;
    E.depth = di;
    [E.enc setDepthClipMode:MTLDepthClipModeClamp];
    [E.enc setViewport:(MTLViewport){ 0, 0, s->pw, s->ph, 0, 1 }];
    forget_encoder_state();
    pass_stats(si, di);
}

/* ======================================================================
 * Draw
 * ====================================================================== */

static float argb_c(uint32_t v, int sh) { return (float)((v >> sh) & 0xFF) / 255.0f; }

static void argb4(float *d, uint32_t v)
{
    d[0] = argb_c(v, 16);
    d[1] = argb_c(v, 8);
    d[2] = argb_c(v, 0);
    d[3] = argb_c(v, 24);
}

static float reg_f(const uint32_t *regs, uint32_t m)
{
    float f;
    memcpy(&f, &regs[m / 4], 4);
    return f;
}

static MTLBlendFactor blend_factor(uint32_t v)
{
    switch (v) {
    case 0: return MTLBlendFactorZero;
    case 1: return MTLBlendFactorOne;
    case 0x300: return MTLBlendFactorSourceColor;
    case 0x301: return MTLBlendFactorOneMinusSourceColor;
    case 0x302: return MTLBlendFactorSourceAlpha;
    case 0x303: return MTLBlendFactorOneMinusSourceAlpha;
    case 0x304: return MTLBlendFactorDestinationAlpha;
    case 0x305: return MTLBlendFactorOneMinusDestinationAlpha;
    case 0x306: return MTLBlendFactorDestinationColor;
    case 0x307: return MTLBlendFactorOneMinusDestinationColor;
    case 0x308: return MTLBlendFactorSourceAlphaSaturated;
    case 0x8001: return MTLBlendFactorBlendColor;
    case 0x8002: return MTLBlendFactorOneMinusBlendColor;
    case 0x8003: return MTLBlendFactorBlendAlpha;
    case 0x8004: return MTLBlendFactorOneMinusBlendAlpha;
    default: return MTLBlendFactorOne;
    }
}

static MTLBlendOperation blend_op(uint32_t v)
{
    switch (v) {
    case 0x800A: return MTLBlendOperationSubtract;
    case 0x800B: return MTLBlendOperationReverseSubtract;
    case 0x8007: return MTLBlendOperationMin;
    case 0x8008: return MTLBlendOperationMax;
    default: return MTLBlendOperationAdd;
    }
}

/* Metal vertex format of a stored attribute, 0 if it must be converted. */
static uint8_t direct_format(uint32_t type, uint32_t size)
{
    static const uint8_t s1[4] = { MTLVertexFormatShortNormalized, MTLVertexFormatShort2Normalized,
                                   MTLVertexFormatShort3Normalized, MTLVertexFormatShort4Normalized };
    static const uint8_t fl[4] = { MTLVertexFormatFloat, MTLVertexFormatFloat2, MTLVertexFormatFloat3,
                                   MTLVertexFormatFloat4 };
    static const uint8_t ub[4] = { MTLVertexFormatUCharNormalized, MTLVertexFormatUChar2Normalized,
                                   MTLVertexFormatUChar3Normalized, MTLVertexFormatUChar4Normalized };
    if (size < 1 || size > 4)
        return 0;
    switch (type) {
    case 0: return size == 4 ? MTLVertexFormatUChar4Normalized_BGRA : 0;
    case 1: return s1[size - 1];
    case 2: return fl[size - 1];
    case 4: return ub[size - 1];
    default: return 0;
    }
}

static size_t elem_bytes(uint32_t type, uint32_t size)
{
    return type == 2 ? 4u * size : (type == 1 || type == 5) ? 2u * size : size;
}

/* One stored attribute value as the NV2A reads it. */
static void convert_attr(const uint8_t *p, uint32_t type, uint32_t size, float *o)
{
    o[0] = o[1] = o[2] = 0.0f;
    o[3] = 1.0f;
    for (uint32_t c = 0; c < size && c < 4; c++) {
        switch (type) {
        case 0: {
            static const int map[4] = { 2, 1, 0, 3 };   /* B, G, R, A bytes -> R, G, B, A */
            o[c] = p[map[c]] / 255.0f;
            break;
        }
        case 1: {
            int16_t s;
            memcpy(&s, p + 2 * c, 2);
            o[c] = s < -32767 ? -1.0f : s / 32767.0f;
            break;
        }
        case 2:
            memcpy(&o[c], p + 4 * c, 4);
            break;
        case 4:
            o[c] = p[c] / 255.0f;
            break;
        case 5: {
            int16_t s;
            memcpy(&s, p + 2 * c, 2);
            o[c] = (float)s;
            break;
        }
        default:
            break;
        }
    }
}

/* Per-draw stage binding result. */
typedef struct {
    id<MTLTexture> tex[4];
    id<MTLSamplerState> smp[4];
} StageBind;

/* Bind texture stage t of a draw (decode and upload as needed). Fills the fragment uniforms. */
static void bind_stage(const Nv2aRawBatch *b, const NvsgCombiner *ck, int t, int target, NvsgFragmentUniforms *fu,
                       StageBind *sb, int *feedback)
{
    const uint32_t *regs = b->regs;
    uint32_t base = (0x1B00u + 0x40u * (uint32_t)t) / 4;
    int kind = nvsg_stage_texture(ck, t);
    uint32_t addr = regs[base + 2], filt = regs[base + 5];
    uint32_t fmt = regs[base + 1], color = (fmt >> 8) & 0xFF;
    int linear, rt = 0, levels = 1;
    uint32_t w, h, pitch = 0;
    id<MTLTexture> tex = nil;

    fu->tscale[t][0] = fu->tscale[t][1] = 1.0f;
    fu->bmask[t] = 0;
    sb->tex[t] = nil;
    sb->smp[t] = nil;
    if (C.probe)
        N.modes_seen[t] |= 1u << nvsg_stage_mode(ck, t);
    if (kind == NVSG_TEX_NONE)
        return;
    if (!((regs[base + 3] >> 30) & 1) || !regs[base]) {
        sb->tex[t] = kind == NVSG_TEX_CUBE ? R.dummycube : R.dummy2d;
        sb->smp[t] = sampler(0, 0, 0, 0, 0, 0);
        return;
    }
    linear = mu_tex_is_linear(color);
    if (linear) {
        w = regs[base + 7] >> 16;
        h = regs[base + 7] & 0xFFFF;
        pitch = regs[base + 4] >> 16;
    } else {
        w = 1u << ((fmt >> 20) & 0xF);
        h = 1u << ((fmt >> 24) & 0xF);
    }
    if (!w || !h || w > 4096 || h > 4096) {
        sb->tex[t] = kind == NVSG_TEX_CUBE ? R.dummycube : R.dummy2d;
        sb->smp[t] = sampler(0, 0, 0, 0, 0, 0);
        return;
    }
    if (linear) {
        fu->tscale[t][0] = 1.0f / (float)w;
        fu->tscale[t][1] = 1.0f / (float)h;
    }
    if (kind == NVSG_TEX_2D) {
        int si = surf_find(b->tex_va[t]);
        if (si >= 0) {
            Surf *s = &s_surf[si];
            float lw = (float)s->tw / (float)s->aa_x, lh = (float)s->th / (float)s->aa_y;
            rt = 1;
            if ((float)w < lw)
                fu->tscale[t][0] *= (float)w / lw;
            if ((float)h < lh)
                fu->tscale[t][1] *= (float)h / lh;
            if (si == target) {
                if (!nvsg_stage_is_read(ck, t)) {
                    sb->tex[t] = R.dummy2d;
                    sb->smp[t] = sampler(0, 0, 0, 0, 0, 0);
                    return;
                }
                *feedback = 1;
                tex = nil;               /* filled with the copy after all stages */
            } else {
                tex = s->tex;
            }
        } else {
            if (!linear && C.mips)
                levels = (int)mu_tex_levels(w, h, (fmt >> 16) & 0xF);
            {
                uint32_t pal = regs[base + 8];
                uint32_t pal_n = 256u >> ((pal >> 2) & 3);
                tex = tex_get(b->tex_va[t], color, w, h, 0, (uint32_t)levels, pitch,
                              (pal & ~0x3Fu) ? b->pal_va[t] : 0, pal_n, 0);
            }
        }
        if (!rt && !tex)
            tex = R.dummy2d;
        if ((addr & 0xF) == 4)
            fu->bmask[t] |= 1;
        if (((addr >> 8) & 0xF) == 4)
            fu->bmask[t] |= 2;
        if (fu->bmask[t]) {
            argb4(fu->border[t], regs[base + 9]);
            if (N.border_n < 16) {
                int seen = 0;
                for (int k = 0; k < N.border_n && !seen; k++)
                    seen = N.border[k][0] == (uint32_t)t && N.border[k][1] == fu->bmask[t] &&
                           N.border[k][2] == regs[base + 9];
                if (!seen) {
                    N.border[N.border_n][0] = (uint32_t)t;
                    N.border[N.border_n][1] = fu->bmask[t];
                    N.border[N.border_n][2] = regs[base + 9];
                    N.border_n++;
                }
            }
        }
    } else {                                     /* cube */
        if (C.cube && nv2a_vk_cube_maps && (fmt & 4)) {
            uint32_t stride = (uint32_t)mu_tex_face_stride(color, w, h, (fmt >> 16) & 0xF);
            tex = rt_cube(b->tex_va[t], w, h, stride);
            if (tex)
                rt = 1;
            else if (w == h) {
                uint32_t pal = regs[base + 8];
                tex = tex_get(b->tex_va[t], color, w, h, stride, 1, 0, (pal & ~0x3Fu) ? b->pal_va[t] : 0,
                              256u >> ((pal >> 2) & 3), 1);
            }
        }
        if (!tex)
            tex = R.dummycube;
    }
    sb->tex[t] = tex;
    {
        uint32_t minf = (filt >> 16) & 0xFF;
        int mag_near = ((filt >> 24) & 0xF) == 1, min_near = minf == 1;
        int nomip = C.title_nomip && minf <= 2 && !rt && levels > 1;
        int mip = !nomip;
        int an = 0;
        if (!mag_near && !min_near && !rt && levels > 1) {
            int a = nv2a_vk_aniso;
            a = a > 16 ? 16 : a;
            an = a >= 16 ? 4 : a >= 8 ? 3 : a >= 4 ? 2 : a >= 2 ? 1 : 0;
        }
        sb->smp[t] = sampler(wrap_index(addr & 0xF), wrap_index((addr >> 8) & 0xF), mag_near, min_near, mip, an);
    }
}

/* The scratch copy of the target a draw also samples. */
static id<MTLTexture> feedback_copy(int si)
{
    Surf *s = &s_surf[si];
    if (!R.feedback || R.feedback.width != s->pw || R.feedback.height != s->ph)
        R.feedback = make_tex(MTLPixelFormatBGRA8Unorm, s->pw, s->ph, MTLTextureUsageShaderRead);
    [frame_blit() copyFromTexture:s->tex toTexture:R.feedback];
    end_blit();
    if (C.pass_trace >= 0 && (R.frame == (uint32_t)C.pass_trace || R.frame == (uint32_t)C.pass_trace + 1))
        fprintf(stderr, "[pass] f%u feedback copy %08X %ux%u\n", R.frame, s->va, s->pw, s->ph);
    return R.feedback;
}

static uint32_t s_vp_gen;
static uint64_t s_vp_key;
static unsigned s_vp_count;
static uint32_t s_const_gen, s_const_serial;
static id<MTLBuffer> s_const_buf;
static NSUInteger s_const_off;
static uint32_t s_attr_gen, s_attr_serial;
static id<MTLBuffer> s_attr_buf;
static NSUInteger s_attr_off;

static int ensure_ready(void);

/* First-time notes of state the renderer does not emulate (printed at the flip). */
static void notes_from_regs(const uint32_t *regs)
{
    if (regs[0x2A4 / 4] && N.fog_n < 8) {
        uint32_t f[4] = { regs[0x29C / 4], regs[0x2A0 / 4], regs[0x9C0 / 4], regs[0x9C4 / 4] };
        int seen = 0;
        for (int i = 0; i < N.fog_n && !seen; i++)
            seen = !memcmp(N.fog[i], f, sizeof f);
        if (!seen)
            memcpy(N.fog[N.fog_n++], f, sizeof f);
    }
    if (!N.wbuffer && (regs[0x290 / 4] >> 16) & 1) {
        N.wbuffer = 1;
        N.wbuffer_ctl = regs[0x290 / 4];
    }
}

/* How each attribute of a draw is fed. */
enum { VA_CONST, VA_DIRECT, VA_CONVERT };

static void classify_attrs(const Nv2aRawBatch *b, uint8_t kind[16], uint8_t fmts[16])
{
    for (int a = 0; a < 16; a++) {
        uint16_t bit = (uint16_t)(1u << a);
        kind[a] = VA_CONVERT;
        fmts[a] = MTLVertexFormatFloat4;
        if (!(b->attr_present & bit)) {
            kind[a] = VA_CONST;
            fmts[a] = MP_FMT_CONSTANT;
        } else if (b->attr_direct & bit) {
            uint8_t f = direct_format(b->direct[a].type, b->direct[a].size);
            if (f && b->direct[a].stride && b->direct[a].stride % 4 == 0 && ((uintptr_t)b->direct[a].ptr & 3) == 0) {
                kind[a] = VA_DIRECT;
                fmts[a] = f;
            }
        }
    }
}

/* Copy the draw's vertex data into the ring and bind all 16 vertex buffers. 0 = no room. */
static int bind_vertices(id<MTLRenderCommandEncoder> e, const Nv2aRawBatch *b, const uint8_t kind[16])
{
    __unsafe_unretained id<MTLBuffer> bufs[16];
    NSUInteger offs[16], strides[16];
    uint32_t n = b->vertex_count;
    struct { uintptr_t lo, hi; NSUInteger off; __unsafe_unretained id<MTLBuffer> buf; } rg[16];
    int nr = 0, nc = 0, conv[16];

    /* absent attributes: their current values, constant step (one copy per command buffer and change) */
    if (s_attr_gen != b->attr_const_gen || s_attr_serial != R.serial || !s_attr_buf) {
        id<MTLBuffer> buf;
        NSUInteger off;
        float *d = ring_alloc(sizeof b->attr_const, 16, &buf, &off);
        if (!d)
            return 0;
        memcpy(d, b->attr_const, sizeof b->attr_const);
        s_attr_buf = buf;
        s_attr_off = off;
        s_attr_gen = b->attr_const_gen;
        s_attr_serial = R.serial;
    }
    /* stored attributes: byte ranges sorted, overlapping ones merged, each copied once */
    for (int a = 0; a < 16; a++) {
        uintptr_t lo, hi;
        int k;
        if (kind[a] == VA_CONVERT)
            conv[nc++] = a;
        if (kind[a] != VA_DIRECT)
            continue;
        lo = (uintptr_t)b->direct[a].ptr;
        hi = lo + (uintptr_t)(n - 1) * b->direct[a].stride + elem_bytes(b->direct[a].type, b->direct[a].size);
        for (k = nr; k > 0 && rg[k - 1].lo > lo; k--)
            rg[k] = rg[k - 1];
        rg[k].lo = lo;
        rg[k].hi = hi;
        nr++;
    }
    {
        int m = 0;
        for (int k = 0; k < nr; k++) {
            if (m && rg[k].lo <= rg[m - 1].hi) {
                if (rg[k].hi > rg[m - 1].hi)
                    rg[m - 1].hi = rg[k].hi;
            } else {
                rg[m++] = rg[k];
            }
        }
        nr = m;
    }
    for (int k = 0; k < nr; k++) {
        id<MTLBuffer> buf;
        uint8_t *d = ring_alloc(rg[k].hi - rg[k].lo, 16, &buf, &rg[k].off);
        if (!d)
            return 0;
        memcpy(d, (const void *)rg[k].lo, rg[k].hi - rg[k].lo);
        rg[k].buf = buf;
    }
    for (int a = 0; a < 16; a++) {
        if (kind[a] == VA_CONST) {
            bufs[a] = s_attr_buf;
            offs[a] = s_attr_off + 16u * (NSUInteger)a;
            strides[a] = MTLAttributeStrideStatic;
        } else if (kind[a] == VA_DIRECT) {
            uintptr_t p = (uintptr_t)b->direct[a].ptr;
            int k = 0;
            while (k < nr - 1 && !(p >= rg[k].lo && p < rg[k].hi))
                k++;
            bufs[a] = rg[k].buf;
            offs[a] = rg[k].off + (p - rg[k].lo);
            strides[a] = b->direct[a].stride;
        }
    }
    /* converted attributes: interleaved float4 per vertex */
    if (nc) {
        id<MTLBuffer> buf;
        NSUInteger off;
        size_t stride = 16u * (size_t)nc;
        float *d = ring_alloc(stride * n, 16, &buf, &off);
        if (!d)
            return 0;
        for (uint32_t v = 0; v < n; v++)
            for (int k = 0; k < nc; k++) {
                int a = conv[k];
                float *o = d + ((size_t)v * nc + k) * 4;
                if (b->attr_direct & (1u << a))
                    convert_attr(b->direct[a].ptr + (size_t)v * b->direct[a].stride, b->direct[a].type,
                                 b->direct[a].size, o);
                else
                    memcpy(o, b->attrs + ((size_t)v * NV2A_RAW_ATTRS + a) * 4, 16);
            }
        for (int k = 0; k < nc; k++) {
            bufs[conv[k]] = buf;
            offs[conv[k]] = off + 16u * (NSUInteger)k;
            strides[conv[k]] = stride;
        }
    }
    [e setVertexBuffers:bufs offsets:offs attributeStrides:strides withRange:NSMakeRange(0, 16)];
    return 1;
}

static void draw_raw(const Nv2aRawBatch *b)
{
    @autoreleasepool {
    const uint32_t *regs = b->regs;
    NvsgCombiner ck;
    int mprim, si, di, cls, feedback = 0;
    uint32_t nidx;
    MpProgram *prog;
    MpPipeKey pk;
    id<MTLRenderPipelineState> pso;
    StageBind sb;
    NvsgFragmentUniforms fu;
    NvsgVertexUniforms vu;
    uint8_t fmts[16];
    uint8_t kind[16];
    uint64_t vkey = 0;
    unsigned vcount = 0;

    if (!ensure_ready())
        return;
    R.last_regs = regs;
    ST.draws++;
    ST_FRAME.draws++;
    if (C.trace_left > 0) {
        C.trace_left--;
        fprintf(stderr, "  [MTLT] draw prim %u verts %u idx %u xform %u surf %08X zeta %08X\n", b->prim,
                b->vertex_count, b->index_count, b->xform, b->color_va, b->zeta_va);
    }
    {
        uint8_t *dirty = nv2a_pb_reg_dirty();      /* instancing is off: keep the executor's marks cleared */
        memset(dirty, 0, 0x2000 / 64);
    }
    if (!b->vertex_count || !mu_prim_plan(b->prim, b->index_count, &mprim, &nidx))
        return;
    cls = mu_prim_class(b->prim);
    si = surf_target(&b->surface, b->color_va);
    if (si < 0)
        return;
    di = depth_for(b->zeta_va, &s_surf[si]);
    R.drawn = 1;
    R.presented = si;
    notes_from_regs(regs);

    /* program */
    nvsg_combiner_from_regs(regs, &ck);
    if (b->xform == 2) {
        if (b->vp_prog_gen != s_vp_gen) {
            s_vp_gen = b->vp_prog_gen;
            s_vp_count = nvsg_vp_length(b->vp_program, b->vp_start, b->vp_slots);
            s_vp_key = nvsg_vp_hash(b->vp_program + b->vp_start, s_vp_count);
        }
        vkey = s_vp_key;
        vcount = s_vp_count;
        if (!vcount)
            return;
    }
    prog = mp_program(&ck, vkey, vcount ? b->vp_program + b->vp_start : NULL, vcount);
    if (!prog)
        return;                  /* compiling: counted by mp_take_frame_stats */

    /* textures */
    memset(&fu, 0, sizeof fu);
    for (int t = 0; t < 4; t++)
        bind_stage(b, &ck, t, si, &fu, &sb, &feedback);
    if (feedback) {
        id<MTLTexture> copy = feedback_copy(si);
        for (int t = 0; t < 4; t++)
            if (!sb.tex[t] && nvsg_stage_texture(&ck, t) == NVSG_TEX_2D)
                sb.tex[t] = copy;
    }

    classify_attrs(b, kind, fmts);

    /* pipeline */
    memset(&pk, 0, sizeof pk);
    pk.prog = prog;
    if (regs[0x304 / 4]) {
        pk.blend = 1;
        pk.src = (uint8_t)blend_factor(regs[0x344 / 4]);
        pk.dst = (uint8_t)blend_factor(regs[0x348 / 4]);
        pk.op = (uint8_t)blend_op(regs[0x350 / 4]);
    }
    {
        uint32_t m = regs[0x358 / 4];
        pk.mask = (uint8_t)(((m >> 16) & 1 ? MTLColorWriteMaskRed : 0) | ((m >> 8) & 1 ? MTLColorWriteMaskGreen : 0) |
                            (m & 1 ? MTLColorWriteMaskBlue : 0) | ((m >> 24) & 1 ? MTLColorWriteMaskAlpha : 0));
    }
    pk.depth = di >= 0;
    memcpy(pk.fmt, fmts, 16);
    pso = mp_pipeline(&pk);
    if (!pso)
        return;

    /* front-and-back culling: Metal has no such mode, triangles draw nothing */
    if (regs[0x308 / 4] && regs[0x39C / 4] == 0x408 && cls == MU_CLASS_TRIANGLES) {
        if (C.probe) {
            N.fab_draws++;
            if (regs[0x32C / 4])
                N.fab_stencil++;
        }
        return;
    }

    /* scene effects look at every draw before its pass */
    if (nv2a_post_scene_active()) {
        NvPostSurf ps = { &s_surf[si], s_surf[si].tex, s_surf[si].pw, s_surf[si].ph, &s_surf[si].gen };
        NvPostDepth pd = { di >= 0 ? s_depth[di].tex : nil, di >= 0 ? s_depth[di].pw : 0, di >= 0 ? s_depth[di].ph : 0 };
        nv2a_post_scene_draw(&ps, di >= 0 ? &pd : NULL, regs);
    }

    begin_pass(si, di, 0, MTLClearColorMake(0, 0, 0, 0), 1.0, 0);
    {
        id<MTLRenderCommandEncoder> e = E.enc;
        Surf *s = &s_surf[si];
        uint32_t zmax = ((regs[0x208 / 4] >> 4) & 0xF) == 1 ? 0xFFFFu : 0xFFFFFFu;

        /* cull, winding */
        {
            int cull = 0, wind;
            if (regs[0x308 / 4]) {
                uint32_t f = regs[0x39C / 4];
                if (f != 0x408)
                    cull = f == 0x404 ? 1 : 2;
            }
            wind = regs[0x3A0 / 4] == 0x901 ? 1 : 0;
            if (cull != E.cull) {
                [e setCullMode:cull == 1 ? MTLCullModeFront : cull == 2 ? MTLCullModeBack : MTLCullModeNone];
                E.cull = cull;
            }
            if (wind != E.wind) {
                [e setFrontFacingWinding:wind ? MTLWindingCounterClockwise : MTLWindingClockwise];
                E.wind = wind;
            }
        }
        /* depth and stencil */
        {
            id<MTLDepthStencilState> ds = di >= 0 ? depth_state(regs) : R.ds_none;
            if ((__bridge void *)ds != E.ds) {
                [e setDepthStencilState:ds];
                E.ds = (__bridge void *)ds;
            }
            if (di >= 0 && regs[0x32C / 4] && (regs[0x368 / 4] & 0xFF) != E.sref) {
                E.sref = regs[0x368 / 4] & 0xFF;
                [e setStencilReferenceValue:E.sref];
            }
        }
        /* polygon offset */
        {
            float bias = 0, slope = 0;
            if (C.zbias && di >= 0 && cls == MU_CLASS_TRIANGLES && regs[0x338 / 4]) {
                float target = s->tw ? (float)s->pw / (float)s->tw : 1.0f;
                bias = reg_f(regs, 0x388) * (zmax == 0xFFFFu ? 256.0f : 1.0f);
                slope = reg_f(regs, 0x384) * (C.zslope ? target : 1.0f);
                if (!N.poly_logged) {
                    N.poly = 1;
                    N.poly_scale = reg_f(regs, 0x384);
                    N.poly_bias = reg_f(regs, 0x388);
                    N.poly_target = target;
                }
            }
            if (bias != E.bias[0] || slope != E.bias[1]) {
                [e setDepthBias:bias slopeScale:slope clamp:0];
                E.bias[0] = bias;
                E.bias[1] = slope;
            }
        }
        if (pk.blend) {
            float bc[4];
            argb4(bc, regs[0x34C / 4]);
            if (memcmp(bc, E.blendc, sizeof bc)) {
                [e setBlendColorRed:bc[0] green:bc[1] blue:bc[2] alpha:bc[3]];
                memcpy(E.blendc, bc, sizeof bc);
            }
        }
        s->gen++;
        if ((__bridge void *)pso != E.pso) {
            [e setRenderPipelineState:pso];
            E.pso = (__bridge void *)pso;
        }
        /* scissor */
        {
            MuRect r = mu_rect_to_stored(mu_scissor_rect(regs[0x200 / 4], regs[0x204 / 4], s->aa_x, s->aa_y, s->tw, s->th),
                                         s->tw, s->th, s->pw, s->ph);
            MTLScissorRect sc;
            if (r.x1 <= r.x0 || r.y1 <= r.y0)
                r = (MuRect){ 0, 0, s->pw, s->ph };
            sc = (MTLScissorRect){ r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0 };
            if (!E.sc_set || memcmp(&sc, &E.sc, sizeof sc)) {
                [e setScissorRect:sc];
                E.sc = sc;
                E.sc_set = 1;
            }
        }
        /* uniforms */
        memset(&vu, 0, sizeof vu);
        vu.surf[0] = 2.0f / (float)s->tw;
        vu.surf[1] = 2.0f / (float)s->th;
        vu.surf[2] = 1.0f / (float)zmax;
        vu.surf[3] = mu_snap_offset(s->tw, s->pw);
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++)
                vu.m[i][j] = b->composite[4 * i + j];
        memcpy(vu.vpoff, b->vp_offset, sizeof vu.vpoff);
        vu.aa[0] = b->aa_sx;
        vu.aa[1] = b->aa_sy;
        vu.aa[2] = b->xform == 1 ? 1.0f : 0.0f;
        vu.aa[3] = mu_snap_offset(s->th, s->ph);
        vu.opt[0] = C.zclamp_pixel ? 0.0f : 1.0f;
        if (!E.vu_set || memcmp(&vu, &E.vu, sizeof vu)) {
            [e setVertexBytes:&vu length:sizeof vu atIndex:16];
            E.vu = vu;
            E.vu_set = 1;
        }
        for (int i = 0; i < 8; i++) {
            argb4(fu.c0[i], regs[0xA60 / 4 + i]);
            argb4(fu.c1[i], regs[0xA80 / 4 + i]);
        }
        argb4(fu.fin0, regs[0x1E20 / 4]);
        argb4(fu.fin1, regs[0x1E24 / 4]);
        {
            uint32_t f = regs[0x2A8 / 4];
            fu.fog[0] = argb_c(f, 0);
            fu.fog[1] = argb_c(f, 8);
            fu.fog[2] = argb_c(f, 16);
            fu.fog[3] = argb_c(f, 24);
        }
        fu.atest[0] = regs[0x300 / 4] ? (float)regs[0x33C / 4] : (float)0x207;
        fu.atest[1] = (float)(regs[0x340 / 4] & 0xFF);
        if (C.zcull && ((regs[0x1D78 / 4] >> 4) & 0xF) == 0 && reg_f(regs, 0x398) > reg_f(regs, 0x394)) {
            fu.zcull[0] = 1.0f;
            fu.zcull[1] = reg_f(regs, 0x394) / (float)zmax;
            fu.zcull[2] = reg_f(regs, 0x398) / (float)zmax;
        }
        if (!E.fu_set || memcmp(&fu, &E.fu, sizeof fu)) {
            [e setFragmentBytes:&fu length:sizeof fu atIndex:0];
            E.fu = fu;
            E.fu_set = 1;
        }
        for (int t = 0; t < 4; t++) {
            if (!sb.tex[t])
                continue;
            if ((__bridge void *)sb.tex[t] != E.tex[t]) {
                [e setFragmentTexture:sb.tex[t] atIndex:(NSUInteger)t];
                E.tex[t] = (__bridge void *)sb.tex[t];
            }
            if ((__bridge void *)sb.smp[t] != E.smp[t]) {
                [e setFragmentSamplerState:sb.smp[t] atIndex:(NSUInteger)t];
                E.smp[t] = (__bridge void *)sb.smp[t];
            }
        }

        if (!bind_vertices(e, b, kind))
            return;
        /* transform constants */
        if (b->xform == 2) {
            if (s_const_gen != b->vp_const_gen || s_const_serial != R.serial || !s_const_buf) {
                float *d = ring_alloc(192 * 16, 256, &s_const_buf, &s_const_off);
                if (!d)
                    return;
                memcpy(d, b->vp_consts, 192 * 16);
                s_const_gen = b->vp_const_gen;
                s_const_serial = R.serial;
            }
            if ((__bridge void *)s_const_buf != E.cbuf || s_const_off != E.coff) {
                [e setVertexBuffer:s_const_buf offset:s_const_off atIndex:17];
                E.cbuf = (__bridge void *)s_const_buf;
                E.coff = s_const_off;
            }
        }
        /* indices */
        {
            id<MTLBuffer> ib;
            NSUInteger ioff;
            int wide = b->vertex_count > 65536;
            void *d = ring_alloc((size_t)nidx * (wide ? 4 : 2), 4, &ib, &ioff);
            static const MTLPrimitiveType pt[] = { MTLPrimitiveTypeTriangle, MTLPrimitiveTypePoint, MTLPrimitiveTypeLine,
                                                    MTLPrimitiveTypeLineStrip, MTLPrimitiveTypeTriangle,
                                                    MTLPrimitiveTypeTriangleStrip };
            if (!d)
                return;
            if (wide)
                mu_prim_indices32(b->prim, b->indices, b->index_count, d);
            else
                mu_prim_indices16(b->prim, b->indices, b->index_count, d);
            [e drawIndexedPrimitives:pt[mprim] indexCount:nidx
                           indexType:wide ? MTLIndexTypeUInt32 : MTLIndexTypeUInt16
                         indexBuffer:ib indexBufferOffset:ioff];
            ST.calls++;
        }
    }
    }
}

/* ======================================================================
 * Clear
 * ====================================================================== */

static void clear(const Nv2aSurface *s, const Nv2aRenderState *rs, uint32_t flags, uint32_t argb, uint32_t zs)
{
    @autoreleasepool {
    int si, di, do_color, do_ds;
    Surf *sf;
    MuRect r;
    uint32_t zmax_z16;
    if (!ensure_ready())
        return;
    if (C.trace_left > 0) {
        C.trace_left--;
        fprintf(stderr, "  [MTLT] clear flags %02X argb %08X zs %08X surf %08X zeta %08X\n", flags, argb, zs,
                s->color_va, rs->zeta_va);
    }
    si = surf_target(s, s->color_va);
    if (si < 0)
        return;
    sf = &s_surf[si];
    di = depth_for(rs->zeta_va, sf);
    r = (MuRect){ 0, 0, sf->tw, sf->th };
    if (R.last_regs)
        r = mu_clear_rect(R.last_regs[0x1D98 / 4], R.last_regs[0x1D9C / 4], sf->aa_x, sf->aa_y, sf->tw, sf->th);
    r = mu_rect_to_stored(r, sf->tw, sf->th, sf->pw, sf->ph);
    if (di >= 0) {
        if (r.x1 > s_depth[di].pw) r.x1 = s_depth[di].pw;
        if (r.y1 > s_depth[di].ph) r.y1 = s_depth[di].ph;
    }
    if (r.x1 <= r.x0 || r.y1 <= r.y0)
        return;
    do_color = (flags & 0xF0) == 0xF0;
    if ((flags & 0xF0) && !do_color) {
        N.partial_clear = 1;
        N.partial_mask = (flags >> 4) & 0xF;
        if (C.probe) {
            N.partial_masks_seen |= 1u << ((flags >> 4) & 0xF);
            N.partial_count++;
        }
    }
    do_ds = di >= 0 && (flags & 3);
    if (!do_color && !do_ds)
        return;
    zmax_z16 = R.last_regs && ((R.last_regs[0x208 / 4] >> 4) & 0xF) == 1;
    {
        double depth = zmax_z16 ? (zs & 0xFFFF) / 65535.0 : (zs >> 8) / 16777215.0;
        uint32_t stencil = zs & 0xFF;
        MTLClearColor cc = MTLClearColorMake(argb_c(argb, 16), argb_c(argb, 8), argb_c(argb, 0), argb_c(argb, 24));
        int full = r.x0 == 0 && r.y0 == 0 && r.x1 == sf->pw && r.y1 == sf->ph &&
                   (di < 0 || (s_depth[di].pw == sf->pw && s_depth[di].ph == sf->ph));
        uint32_t cflags = (do_color ? 0xF0u : 0) | (do_ds ? (flags & 3) : 0);
        if (full && E.surf != si) {
            begin_pass(si, di, cflags, cc, depth, stencil);
        } else {
            id<MTLRenderCommandEncoder> e;
            float c4[4] = { (float)cc.red, (float)cc.green, (float)cc.blue, (float)cc.alpha };
            float z = (float)depth;
            begin_pass(si, di, 0, cc, 1.0, 0);
            e = E.enc;
            [e setRenderPipelineState:R.clear[do_color][di >= 0]];
            [e setCullMode:MTLCullModeNone];
            [e setDepthStencilState:di >= 0 ? R.clear_ds[do_ds && (flags & 1)][do_ds && (flags & 2) ? 1 : 0] : R.ds_none];
            [e setStencilReferenceValue:stencil];
            [e setDepthBias:0 slopeScale:0 clamp:0];
            [e setViewport:(MTLViewport){ r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0, 0, 1 }];
            [e setScissorRect:(MTLScissorRect){ r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0 }];
            [e setVertexBytes:&z length:4 atIndex:0];
            [e setFragmentBytes:c4 length:16 atIndex:0];
            [e drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
            [e setViewport:(MTLViewport){ 0, 0, sf->pw, sf->ph, 0, 1 }];
            forget_encoder_state();
        }
        sf->gen++;
        R.presented = si;
    }
    }
}

/* ======================================================================
 * Setup
 * ====================================================================== */

static const char kFixedMsl[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "struct QOut { float4 pos [[position]]; float2 uv; };\n"
    "vertex QOut q_vs(uint vid [[vertex_id]], constant float4& r [[buffer(0)]]) {\n"
    "    bool right = (vid & 1) != 0, bottom = (vid & 2) != 0;\n"
    "    QOut o;\n"
    "    o.pos = float4(right ? 1.0 : -1.0, bottom ? -1.0 : 1.0, 0.0, 1.0);\n"
    "    o.uv = float2(right ? r.z : r.x, bottom ? r.w : r.y);\n"
    "    return o;\n"
    "}\n"
    "fragment float4 q_copy(QOut in [[stage_in]], texture2d<float> t [[texture(0)]], sampler s [[sampler(0)]]) {\n"
    "    return t.sample(s, in.uv);\n"
    "}\n"
    "struct SOut { float4 pos [[position]]; };\n"
    "vertex SOut s_vs(uint vid [[vertex_id]], constant float& z [[buffer(0)]]) {\n"
    "    SOut o;\n"
    "    o.pos = float4((vid & 1) != 0 ? 1.0 : -1.0, (vid & 2) != 0 ? -1.0 : 1.0, z, 1.0);\n"
    "    return o;\n"
    "}\n"
    "fragment float4 s_fs(SOut in [[stage_in]], constant float4& c [[buffer(0)]]) { return c; }\n";

static id<MTLTexture> nvpost_make_tex(MTLPixelFormat f, uint32_t w, uint32_t h, MTLTextureUsage u) { return make_tex(f, w, h, u); }
static id<MTLBlitCommandEncoder> nvpost_blit(void) { return frame_blit(); }
static id<MTLCommandBuffer> nvpost_cmd(void) { return R.cb; }

static int setup(void)
{
    NSError *err = nil;
    id<MTLLibrary> lib;
    read_settings();
    R.layer = (__bridge CAMetalLayer *)nv2a_mtl_host_layer();
    R.headless = R.layer == nil;
    R.dev = R.layer.device ? R.layer.device : MTLCreateSystemDefaultDevice();
    if (!R.dev) {
        LOG("no Metal device\n");
        return 0;
    }
    if (R.layer) {
        R.layer.device = R.dev;
        R.layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        R.layer.framebufferOnly = !C.overlay_shot;
        R.layer.maximumDrawableCount = 3;
        R.layer.displaySyncEnabled = nv2a_post_pace_mode() != 0;
    }
    R.q = [R.dev newCommandQueue];
    R.inflight = dispatch_semaphore_create(SLOTS);

    R.copts = [MTLCompileOptions new];
    if (@available(macOS 15.0, *))
        R.copts.mathMode = MTLMathModeSafe;
    {
        const char *lang = getenv("RECOMP_MTL_LANG");
        int maj = 3, min = 0;
        if (lang && *lang && sscanf(lang, "%d.%d", &maj, &min) < 1)
            maj = 3;
        if (!(lang && !strcmp(lang, "0")))
            R.copts.languageVersion = (MTLLanguageVersion)((maj << 16) | min);
        LOG("shader language %s\n", lang && !strcmp(lang, "0") ? "default" : (maj == 3 && min == 0) ? "3.0" : lang);
    }
    if (C.invariant) {
        R.copts.preserveInvariance = YES;
        R.copts.preprocessorMacros = @{ @"NV_INVARIANT" : @"[[invariant]]" };
    }
    LOG("invariant positions %s\n", C.invariant ? "on" : "off");

    R.maxdim = [R.dev supportsFamily:MTLGPUFamilyApple3] ? 16384 : 8192;
    R.bc = R.dev.supportsBCTextureCompression && C.dxt;
    R.scale = nv2a_post_scale_start(R.layer ? R.layer.drawableSize.height : 0, R.maxdim);
    LOG("%s\n", R.dev.name.UTF8String);

    lib = [R.dev newLibraryWithSource:@(kFixedMsl) options:R.copts error:&err];
    if (!lib) {
        LOG("fixed shaders: %s\n", err.localizedDescription.UTF8String);
        return 0;
    }
    {
        MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
        d.vertexFunction = [lib newFunctionWithName:@"q_vs"];
        d.fragmentFunction = [lib newFunctionWithName:@"q_copy"];
        d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
        R.copy = [R.dev newRenderPipelineStateWithDescriptor:d error:&err];
        if (!R.copy) {
            LOG("copy pipeline: %s\n", err.localizedDescription.UTF8String);
            return 0;
        }
        for (int cw = 0; cw < 2; cw++)
            for (int dp = 0; dp < 2; dp++) {
                d = [MTLRenderPipelineDescriptor new];
                d.vertexFunction = [lib newFunctionWithName:@"s_vs"];
                d.fragmentFunction = [lib newFunctionWithName:@"s_fs"];
                d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
                d.colorAttachments[0].writeMask = cw ? MTLColorWriteMaskAll : MTLColorWriteMaskNone;
                if (dp)
                    d.depthAttachmentPixelFormat = d.stencilAttachmentPixelFormat = MTLPixelFormatDepth32Float_Stencil8;
                R.clear[cw][dp] = [R.dev newRenderPipelineStateWithDescriptor:d error:&err];
                if (!R.clear[cw][dp]) {
                    LOG("clear pipeline: %s\n", err.localizedDescription.UTF8String);
                    return 0;
                }
            }
    }
    for (int zw = 0; zw < 2; zw++)
        for (int sr = 0; sr < 2; sr++) {
            MTLDepthStencilDescriptor *d = [MTLDepthStencilDescriptor new];
            d.depthCompareFunction = MTLCompareFunctionAlways;
            d.depthWriteEnabled = zw;
            if (sr) {
                MTLStencilDescriptor *s = [MTLStencilDescriptor new];
                s.stencilCompareFunction = MTLCompareFunctionAlways;
                s.stencilFailureOperation = s.depthFailureOperation = s.depthStencilPassOperation =
                    MTLStencilOperationReplace;
                s.readMask = s.writeMask = 0xFF;
                d.frontFaceStencil = d.backFaceStencil = s;
            }
            R.clear_ds[zw][sr] = [R.dev newDepthStencilStateWithDescriptor:d];
        }
    {
        MTLDepthStencilDescriptor *d = [MTLDepthStencilDescriptor new];
        d.depthCompareFunction = MTLCompareFunctionAlways;
        R.ds_none = [R.dev newDepthStencilStateWithDescriptor:d];
    }
    {
        MTLSamplerDescriptor *d = [MTLSamplerDescriptor new];
        d.minFilter = d.magFilter = MTLSamplerMinMagFilterLinear;
        d.sAddressMode = d.tAddressMode = d.rAddressMode = MTLSamplerAddressModeClampToEdge;
        R.linear = [R.dev newSamplerStateWithDescriptor:d];
    }
    {
        NvPostHost h = { R.dev, R.copts, R.linear, nvpost_make_tex, end_pass, end_blit, nvpost_blit, nvpost_cmd };
        nv2a_post_init(&h);
    }
    for (int i = 0; i < SLOTS; i++) {
        Slot *s = &R.slot[i];
        int idx = i;
        s->main_ring = [R.dev newBufferWithLength:RING_BYTES
                                          options:MTLResourceStorageModeShared | MTLResourceCPUCacheModeWriteCombined];
        if (!s->main_ring) {
            LOG("frame ring allocation failed\n");
            return 0;
        }
        pthread_mutex_init(&s->mu, NULL);
        R.frame_done[i] = ^(id<MTLCommandBuffer> cb) { slot_done(idx, cb, 1); };
        s_upload_done[i] = ^(id<MTLCommandBuffer> cb) { slot_done(idx, cb, 0); };
    }
    R.presented_handler = ^(id<MTLDrawable> d) {
        double t = d.presentedTime;
        if (nv2a_post_pace_mode() != 0)
            nv2a_post_pace_shown(t);
        if (C.fps_log)
            nv2a_ft_presented(t);
    };
    R.rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    R.cur = SLOTS - 1;
    begin_frame();
    tex_init_tables();
    R.dummy2d = make_tex(MTLPixelFormatBGRA8Unorm, 1, 1, MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget);
    {
        MTLTextureDescriptor *d = [MTLTextureDescriptor textureCubeDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                        size:1 mipmapped:NO];
        d.usage = MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget;
        d.storageMode = MTLStorageModePrivate;
        R.dummycube = [R.dev newTextureWithDescriptor:d];
    }
    upload_clear(R.dummy2d, MTLClearColorMake(0, 0, 0, 0), 0);
    upload_clear(R.dummycube, MTLClearColorMake(0, 0, 0, 0), 0);
    LOG("ready%s: BC %s, surfaces up to %u, vertex strides dynamic\n", R.headless ? " (headless)" : "",
        R.bc ? "yes" : "no", R.maxdim);
    mp_init(R.dev, R.copts, C.atest_round, C.cache_path[0] ? C.cache_path : NULL, C.gl_trace);
    mp_prewarm();
    LOG("instancing off\n");
    fprintf(stderr, "[mtl] depth clamped %s\n", C.zclamp_pixel ? "per pixel" : "per vertex (RECOMP_MTL_ZCLAMP_PIXEL=0)");
    return 1;
}

static int ensure_ready(void)
{
    if (R.state == 0) {
        @autoreleasepool {
            R.state = setup() ? 1 : -1;
        }
    }
    return R.state == 1;
}

/* ======================================================================
 * Flip: dumps, present, commit
 * ====================================================================== */

/* Read a texture back (waits for the GPU): BGRA rows into a new buffer the caller frees. */
static uint8_t *read_back(id<MTLTexture> tex, uint32_t *w, uint32_t *h)
{
    id<MTLBuffer> buf;
    uint8_t *out;
    size_t row;
    *w = (uint32_t)tex.width;
    *h = (uint32_t)tex.height;
    row = (size_t)*w * 4;
    buf = [R.dev newBufferWithLength:row * *h options:MTLResourceStorageModeShared];
    if (!buf)
        return NULL;
    [frame_blit() copyFromTexture:tex sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
                       sourceSize:MTLSizeMake(*w, *h, 1) toBuffer:buf destinationOffset:0
              destinationBytesPerRow:row destinationBytesPerImage:row * *h];
    end_blit();
    end_pass();
    if (R.up) {
        upload_end_blit();
        commit(R.up, 0, 0);
        R.up = nil;
    }
    {
        id<MTLCommandBuffer> cb = R.cb;
        commit(cb, 0, 1);
        [cb waitUntilCompleted];
        R.cb = [R.q commandBuffer];
        R.serial++;
    }
    out = malloc(row * *h);
    if (out)
        memcpy(out, buf.contents, row * *h);
    return out;
}

static void dump_texture(id<MTLTexture> tex, const char *path)
{
    uint32_t w, h;
    uint8_t *px = read_back(tex, &w, &h);
    if (px) {
        mu_write_bmp(path, px, w, h, (size_t)w * 4);
        free(px);
    }
}

static id<MTLTexture> s_fxaa_scratch;

static void dump_frame(const char *stem)
{
    char path[700];
    Surf *s = &s_surf[R.presented];
    snprintf(path, sizeof path, "%s.bmp", stem);
    dump_texture(s->tex, path);
    if (nv2a_post_fxaa_on()) {
        static const float whole[4] = { 0, 0, 1, 1 };
        if (!s_fxaa_scratch || s_fxaa_scratch.width != s->pw || s_fxaa_scratch.height != s->ph)
            s_fxaa_scratch = make_tex(MTLPixelFormatBGRA8Unorm, s->pw, s->ph,
                                      MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget);
        copy_quad(s->tex, s_fxaa_scratch, 0, whole, (MTLViewport){ 0, 0, s->pw, s->ph, 0, 1 }, 1, COPY_FXAA);
        snprintf(path, sizeof path, "%s_fxaa.bmp", stem);
        dump_texture(s_fxaa_scratch, path);
    }
}

static void dump_surfaces(const char *stem)
{
    const char *p = C.dump_surf;
    while (*p) {
        char *end;
        unsigned long va = strtoul(p, &end, 16);
        int si;
        if (end == p)
            break;
        if ((si = surf_find((uint32_t)va)) >= 0) {
            char path[700];
            snprintf(path, sizeof path, "%s_%08X.bmp", stem, (uint32_t)va);
            dump_texture(s_surf[si].tex, path);
        }
        p = *end == ',' ? end + 1 : end;
    }
}

static void dumps(void)
{
    char stem[600];
    int have = R.drawn && R.presented >= 0;
    if (C.dump_at_left > 0 && have && R.first_flip_ms > 0 && (now_ms() - R.first_flip_ms) / 1000.0 >= C.dump_at_secs) {
        snprintf(stem, sizeof stem, "%sat%05u", C.dump_prefix[0] ? C.dump_prefix : "f", R.frame);
        {
            char path[700];
            snprintf(path, sizeof path, "%s.bmp", stem);
            dump_texture(s_surf[R.presented].tex, path);
        }
        if (C.dump_surf[0])
            dump_surfaces(stem);
        nv2a_ft_dump_written();
        C.dump_at_left--;
    }
    if (C.dump_prefix[0] && have && R.frame % (uint32_t)C.dump_every == 0) {
        snprintf(stem, sizeof stem, "%s%05u", C.dump_prefix, R.frame);
        dump_frame(stem);
        nv2a_ft_dump_written();
    }
}

static void rebuild_surfaces(double k)
{
    static const float whole[4] = { 0, 0, 1, 1 };
    end_pass();
    R.scale = k;
    LOG("rendering at %gx\n", k);
    for (int i = 0; i < MAX_SURF; i++) {
        Surf *s = &s_surf[i];
        uint32_t pw, ph;
        id<MTLTexture> t;
        if (!s->live)
            continue;
        stored_size(s->tw, s->th, &pw, &ph);
        if (pw == s->pw && ph == s->ph)
            continue;
        t = make_tex(MTLPixelFormatBGRA8Unorm, pw, ph, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
        if (!t)
            continue;
        copy_quad(s->tex, t, 0, whole, (MTLViewport){ 0, 0, pw, ph, 0, 1 }, 1, COPY_PLAIN);
        s->tex = t;
        s->pw = pw;
        s->ph = ph;
        s->gen++;
    }
    for (int i = 0; i < MAX_DEPTH; i++) {
        s_depth[i].live = 0;
        s_depth[i].tex = nil;
    }
}

static void present(void)
{
    id<CAMetalDrawable> d;
    CGSize ds;
    double ww, wh;
    nv2a_mtl_host_gate();
    ds = R.layer.drawableSize;
    if (ds.width < 1 || ds.height < 1)
        return;
    d = [R.layer nextDrawable];
    if (!d)
        return;
    ww = ds.width;
    wh = ds.height;
    end_pass();
    end_blit();
    if (R.drawn && R.presented >= 0) {
        Surf *s = &s_surf[R.presented];
        double lw = (double)s->tw / s->aa_x, lh = (double)s->th / s->aa_y, u0, u1;
        if (xbox_video_widescreen() && lw < 1.5 * lh)
            lw = lh * 16.0 / 9.0;
        if (nv2a_post_crop(ww, wh, lw, lh, s->tw, s->aa_x, &u0, &u1)) {
            float uv[4] = { (float)u0, 0.0f, (float)u1, 1.0f };
            copy_quad(s->tex, d.texture, 0, uv, (MTLViewport){ 0, 0, ww, wh, 0, 1 }, 1, COPY_PRESENT);
        } else {
            static const float whole[4] = { 0, 0, 1, 1 };
            double sc = fmin(ww / lw, wh / lh), dw = floor(lw * sc), dh = floor(lh * sc);
            if (C.fill) {
                dw = ww;
                dh = wh;
            }
            copy_quad(s->tex, d.texture, 0, whole,
                      (MTLViewport){ (double)(int)((ww - dw) / 2), (double)(int)((wh - dh) / 2), dw, dh, 0, 1 }, 1,
                      COPY_PRESENT);
        }
    } else {
        copy_quad(nil, d.texture, 0, NULL, (MTLViewport){ 0 }, 1, COPY_PLAIN);
    }
    nv2a_post_fps_counter(R.cb, d.texture);
    if (nv2a_mtl_overlay_hook)
        nv2a_mtl_overlay_hook((__bridge void *)R.cb, (__bridge void *)d.texture);
    if (nv2a_post_pace_mode() != 0 || C.fps_log)
        [d addPresentedHandler:R.presented_handler];
    if (nv2a_post_pace_mode() == 2)
        [R.cb presentDrawable:d afterMinimumDuration:nv2a_post_pace_hold()];
    else
        [R.cb presentDrawable:d];
}

static void print_notes(void)
{
    for (; N.fog_printed < N.fog_n; N.fog_printed++) {
        const uint32_t *f = N.fog[N.fog_printed];
        fprintf(stderr, "[metal] fog unit enabled (mode %X gen %X params %X %X): not emulated\n", f[0], f[1], f[2], f[3]);
    }
    if (N.wbuffer && !N.wbuffer_logged) {
        N.wbuffer_logged = 1;
        fprintf(stderr, "[metal] W-buffer depth in use (CONTROL0 %08X): depth is stored as z/w\n", N.wbuffer_ctl);
    }
    if (N.poly && !N.poly_logged) {
        N.poly_logged = 1;
        fprintf(stderr, "[mtl] polygon offset in use (scale %g, bias %g; target scale %g)\n", N.poly_scale, N.poly_bias,
                N.poly_target);
    }
    for (; N.border_printed < N.border_n; N.border_printed++)
        fprintf(stderr, "[metal] border addressing: stage %u s/t %u colour %08X\n", N.border[N.border_printed][0],
                N.border[N.border_printed][1], N.border[N.border_printed][2]);
    if (N.partial_clear && !N.partial_logged) {
        N.partial_logged = 1;
        LOG("clear with a partial colour mask (0x%X) not done yet\n", N.partial_mask);
    }
    if (N.ring_full && !N.ring_logged) {
        N.ring_logged = 1;
        LOG("frame ring (%u MB) full: continued in a new buffer\n", RING_BYTES >> 20);
    }
    if (C.probe) {
        for (int t = 0; t < 4; t++) {
            uint32_t fresh = N.modes_seen[t] & ~N.modes_logged[t];
            for (int m = 0; m < 32; m++)
                if (fresh & (1u << m))
                    fprintf(stderr, "[probe] frame %u: stage %d uses texture mode %d%s\n", R.frame, t, m,
                            m >= 6 && m <= 18 && m != 15 && m != 16 ? " (bump/BRDF/dot: sampled as 2D)" : "");
            N.modes_logged[t] |= fresh;
        }
        if (R.frame % 600 == 0 && (N.partial_count || N.fab_draws))
            fprintf(stderr, "[probe] frame %u: partial colour clears %u (masks %04X), front-and-back culled draws %u "
                    "(%u with stencil)\n", R.frame, N.partial_count, N.partial_masks_seen, N.fab_draws, N.fab_stencil);
    }
}

/* RECOMP_MTL_PROBE: does guest code write into memory the GPU renders to? */
static void probe_surface_writes(void)
{
    static uint32_t hashes[MAX_SURF], vas[MAX_SURF];
    if (R.frame % 60)
        return;
    for (int i = 0; i < MAX_SURF; i++) {
        Surf *s = &s_surf[i];
        uint32_t h;
        if (!s->live)
            continue;
        h = mu_hash_full(guest(s->va), 4096);
        if (vas[i] == s->va && hashes[i] != h) {
            N.surf_cpu_writes++;
            fprintf(stderr, "[probe] frame %u: guest memory under surface 0x%08X (%ux%u) changed\n", R.frame, s->va,
                    s->tw, s->th);
        }
        vas[i] = s->va;
        hashes[i] = h;
    }
}

static void frame_logs(double now)
{
    double interval = R.last_flip_ms > 0 ? now - R.last_flip_ms : 0;
    MpFrameStats ps;
    mp_take_frame_stats(&ps);
    if (C.fps_log && R.last_flip_ms > 0)
        nv2a_ft_flip(interval);
    if (now - R.hitch_window_start > 10000.0) {
        R.hitch_window_start = now;
        R.hitch_lines = 0;
    }
    if (interval > 50.0 && R.hitch_lines < 30) {
        R.hitch_lines++;
        fprintf(stderr, "[hitch] frame %u: %.0f ms -- %u programs compiled (%.0f ms), %u textures %.1f MB (%.0f ms), "
                "%u draws, %u pipelines (%u draws waited)\n", R.frame, interval, ps.programs, ps.ms,
                ST_FRAME.tex_uploads, ST_FRAME.tex_mb, ST_FRAME.tex_ms, ST_FRAME.draws, ps.pipelines, ps.waits);
    }
    R.fps_frames++;
    if (C.fps_log) {
        if (R.fps_window_start <= 0)
            R.fps_window_start = now;
        else if (now - R.fps_window_start >= 10000.0) {
            double secs = (now - R.fps_window_start) / 1000.0;
            char vb[128];
            xbox_vblank_report(secs, vb, sizeof vb);
            fprintf(stderr, "[fps] %.1f fps (frame %u), %s\n", R.fps_frames / secs, R.frame, vb);
            pthread_mutex_lock(&R.gpu_mu);
            fprintf(stderr, "[gpu] command buffers: %.2f ms average, %.2f ms maximum, %u completed (GPU execution, "
                    "excludes queue wait)\n", R.gpu_count ? R.gpu_sum_ms / R.gpu_count : 0.0, R.gpu_max_ms, R.gpu_count);
            R.gpu_sum_ms = R.gpu_max_ms = 0;
            R.gpu_count = 0;
            pthread_mutex_unlock(&R.gpu_mu);
            nv2a_ft_report(secs);
            R.fps_window_start = now;
            R.fps_frames = 0;
        }
    }
    if (C.draw_stats && R.frame % 300 == 0) {
        static uint32_t base_frame;
        uint32_t n = R.frame - base_frame ? R.frame - base_frame : 1;
        fprintf(stderr, "[mtl] per frame: %u draws -> %u draw calls (0 instances appended), %u passes (%u split by "
                "blits, %u without depth), load %.1f MB store %.1f MB\n", ST.draws / n, ST.calls / n, ST.passes / n,
                ST.split / n, ST.nodepth / n, ST.load_mb / n, ST.store_mb / n);
        memset(&ST, 0, sizeof ST);
        base_frame = R.frame;
    }
    memset(&ST_FRAME, 0, sizeof ST_FRAME);
}

static void fps_limit(void)
{
    static double last;
    double gap;
    if (!C.fps_limit)
        return;
    gap = 1000.0 / C.fps_limit;
    for (;;) {
        double left = last + gap - now_ms();
        struct timespec ts;
        if (last <= 0 || left <= 0)
            break;
        ts.tv_sec = (time_t)(left / 1000.0);
        ts.tv_nsec = (long)((left - ts.tv_sec * 1000.0) * 1e6);
        nanosleep(&ts, NULL);
    }
    last = now_ms();
}

static void flip(void)
{
    @autoreleasepool {
    double now;
    if (!ensure_ready())
        return;
    fps_limit();
    R.frame++;
    now = now_ms();
    if (R.first_flip_ms <= 0)
        R.first_flip_ms = now;
    if (C.trace_left > 0) {
        C.trace_left--;
        fprintf(stderr, "  [MTLT] flip %u\n", R.frame);
    }
    frame_logs(now);
    R.last_flip_ms = now;
    end_pass();
    end_blit();
    {
        double k;
        if (nv2a_post_scale_flip(R.scale, R.layer ? R.layer.drawableSize.height : 0, &k))
            rebuild_surfaces(k);
    }
    dumps();
    if (!R.headless)
        present();
    {
        NvPostSurf ps = { 0 };
        if (R.presented >= 0) {
            Surf *s = &s_surf[R.presented];
            ps = (NvPostSurf){ s, s->tex, s->pw, s->ph, &s->gen };
        }
        nv2a_post_flip(R.presented >= 0 ? &ps : NULL);
    }
    mp_flip();
    if (C.probe)
        probe_surface_writes();
    print_notes();
    end_pass();
    end_blit();
    nv2a_mtl_host_gate();
    if (R.up) {
        upload_end_blit();
        commit(R.up, 0, 0);
        R.up = nil;
    }
    commit(R.cb, 1, 1);
    R.cb = nil;
    begin_frame();
    }
}

/* ======================================================================
 * Registration, quit
 * ====================================================================== */

static void draw_unused(const Nv2aSurface *s, const Nv2aBatch *b) { (void)s; (void)b; }

static const Nv2aBackend kBackend = { clear, draw_unused, flip, draw_raw, NV2A_BACKEND_RAW_DIRECT };

void nv2a_mtl_install(void)
{
    nv2a_backend_register(&kBackend);
    fprintf(stderr, "[BOOT] NV2A Metal renderer registered\n");
}

void nv2a_mtl_wait_gpu(int timeout_ms)
{
    double t0 = now_ms();
    while (__atomic_load_n(&R.completed, __ATOMIC_ACQUIRE) < __atomic_load_n(&R.committed, __ATOMIC_ACQUIRE) &&
           now_ms() - t0 < timeout_ms) {
        struct timespec ts = { 0, 1000000 };
        nanosleep(&ts, NULL);
    }
    mp_finish();
}
