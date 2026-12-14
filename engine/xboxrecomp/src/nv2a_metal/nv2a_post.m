/*
 * nv2a_post.m -- the picture effects of the Metal renderer (see nv2a_post.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 sanyokkua and contributors
 *
 * Gamma, FXAA, bloom, ambient occlusion with the scene detection and fade,
 * render scale and square pixels, mip level choice and sampler policy, the
 * 16:10 crop, the FPS counter and present pacing. Written from a behaviour
 * description (formulas, constants, order of passes; docs/PORTING.md) and the
 * public FXAA 3.11 algorithm.
 *
 * Cost: every effect has its own switch. With gamma Original, FXAA off and
 * Effects Off, the present is the renderer's plain copy and no effect pass,
 * copy or texture exists. All pipelines are built in nv2a_post_init.
 *
 * Failure policy: if the effects' shaders do not compile, the effects switch
 * themselves off (one log line each) and the renderer carries on with the plain
 * copy; nothing here can stop the game from drawing.
 */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "nv2a_post.h"

/* Renderer and game owned values (weak definitions live in mtl_render.m). */
extern volatile int nv2a_vk_scale_pct, nv2a_vk_fxaa, nv2a_vk_aniso, nv2a_vk_square;
extern volatile int nv2a_mtl_fps_overlay;
extern volatile float nfsu2_hud_visible;
extern volatile uint32_t nfsu2_movie_draws;
extern int xbox_video_widescreen(void);
extern long long xbox_vblank_period_us(void);
extern long long xbox_vblank_next_us(void);
extern void xbox_vblank_nudge(long long us);

#define PLOG(...) fprintf(stderr, "  [MTL] " __VA_ARGS__)

/* ======================================================================
 * Shaders
 * ====================================================================== */

#define MSL(...) #__VA_ARGS__

/* All effect passes draw the renderer's 4-vertex strip over the viewport with a
 * uv rectangle (u0, v0, u1, v1) at vertex buffer 0; uv (0,0) is the top left. */
static const char *const kFxMsl =
"#include <metal_stdlib>\nusing namespace metal;\n"
MSL(
struct FxV { float4 pos [[position]]; float2 uv; };

/* Per-run constants of the scene passes (FxParams in C). */
struct FxParams {
    float4 view;        /* near, far, scene width, scene height (stored pixels) */
    float4 occ;         /* strength, radius, fade distance, debug (1: show the occlusion term) */
    float4 mixing;      /* bloom amount, fade-in k, blur step x, blur step y (uv) */
};

vertex FxV fx_quad(uint vid [[vertex_id]], constant float4& rect [[buffer(0)]]) {
    bool right = (vid & 1) != 0, bottom = (vid & 2) != 0;
    FxV o;
    o.pos = float4(right ? 1.0 : -1.0, bottom ? -1.0 : 1.0, 0.0, 1.0);
    o.uv = float2(right ? rect.z : rect.x, bottom ? rect.w : rect.y);
    return o;
}

static float fx_luma(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }

/* G = (exponent, tint r, g, b); (1, 1, 1, 1) is the identity. */
static float3 fx_curve(float3 c, float4 G) {
    if (G.x == 1.0 && all(G.yzw == 1.0))
        return c;
    return pow(max(c, 0.0), float3(G.x)) * G.yzw;
}

/* ---- present: gamma alone ---- */
fragment float4 fx_grade(FxV in [[stage_in]], texture2d<float> src [[texture(0)]],
                         sampler smp [[sampler(0)]], constant float4& G [[buffer(0)]]) {
    float4 c = src.sample(smp, in.uv);
    return float4(fx_curve(c.rgb, G), c.a);
}

/* ---- present: FXAA 3.11 (quality path) in the source's texels, then gamma ---- */
fragment float4 fx_smooth_edges(FxV in [[stage_in]], texture2d<float> src [[texture(0)]],
                                sampler smp [[sampler(0)]], constant float4& G [[buffer(0)]]) {
    const float advance[7] = { 1.0, 1.0, 1.5, 2.0, 2.0, 4.0, 8.0 };
    float2 uv = in.uv;
    float2 texel = 1.0 / float2(src.get_width(), src.get_height());
    float3 rgb = src.sample(smp, uv).rgb;
    float mid = fx_luma(rgb);
    /* x up, y down, z left, w right; then x up-left, y up-right, z down-left, w down-right */
    float4 side = float4(fx_luma(src.sample(smp, uv, int2(0, -1)).rgb),
                         fx_luma(src.sample(smp, uv, int2(0, 1)).rgb),
                         fx_luma(src.sample(smp, uv, int2(-1, 0)).rgb),
                         fx_luma(src.sample(smp, uv, int2(1, 0)).rgb));
    float hi = max(mid, max(max(side.x, side.y), max(side.z, side.w)));
    float lo = min(mid, min(min(side.x, side.y), min(side.z, side.w)));
    float contrast = hi - lo;
    if (contrast >= max(0.0312, 0.125 * hi)) {
        float4 corner = float4(fx_luma(src.sample(smp, uv, int2(-1, -1)).rgb),
                               fx_luma(src.sample(smp, uv, int2(1, -1)).rgb),
                               fx_luma(src.sample(smp, uv, int2(-1, 1)).rgb),
                               fx_luma(src.sample(smp, uv, int2(1, 1)).rgb));
        float vert_pair = side.x + side.y, horz_pair = side.z + side.w;
        float west = corner.x + corner.z, east = corner.y + corner.w;
        float north = corner.x + corner.y, south = corner.z + corner.w;
        float across_rows = abs(west - 2.0 * side.z) + 2.0 * abs(vert_pair - 2.0 * mid)
                          + abs(east - 2.0 * side.w);
        float across_cols = abs(north - 2.0 * side.x) + 2.0 * abs(horz_pair - 2.0 * mid)
                          + abs(south - 2.0 * side.y);
        bool horizontal = across_rows >= across_cols;
        /* the two neighbours across the edge: before (up / left) and after (down / right) */
        float before = horizontal ? side.x : side.z, after = horizontal ? side.y : side.w;
        float rise_before = before - mid, rise_after = after - mid;
        bool toward_before = abs(rise_before) >= abs(rise_after);
        float limit = 0.25 * max(abs(rise_before), abs(rise_after));
        float step = horizontal ? texel.y : texel.x;
        float edge_luma = 0.5 * ((toward_before ? before : after) + mid);
        if (toward_before)
            step = -step;
        float2 normal = horizontal ? float2(0.0, 1.0) : float2(1.0, 0.0);
        float2 along = horizontal ? float2(texel.x, 0.0) : float2(0.0, texel.y);
        float2 start = uv + normal * (step * 0.5);

        /* walk both ways along the edge until its luma leaves the edge's average */
        float2 back = start - along, fwd = start + along;
        float back_d = 0.0, fwd_d = 0.0;
        bool back_end = false, fwd_end = false;
        for (int i = 0; i < 7 && !(back_end && fwd_end); i++) {
            if (!back_end) {
                back_d = fx_luma(src.sample(smp, back).rgb) - edge_luma;
                back_end = abs(back_d) >= limit;
            }
            if (!fwd_end) {
                fwd_d = fx_luma(src.sample(smp, fwd).rgb) - edge_luma;
                fwd_end = abs(fwd_d) >= limit;
            }
            if (!back_end) back -= along * advance[i];
            if (!fwd_end) fwd += along * advance[i];
        }
        float dist_back = horizontal ? uv.x - back.x : uv.y - back.y;
        float dist_fwd = horizontal ? fwd.x - uv.x : fwd.y - uv.y;
        bool back_nearer = dist_back < dist_fwd;
        float end_delta = back_nearer ? back_d : fwd_d;
        float span_shift = 0.5 - min(dist_back, dist_fwd) / (dist_back + dist_fwd);
        if ((end_delta < 0.0) == (mid < edge_luma))
            span_shift = 0.0;

        float neighbourhood = (2.0 * (vert_pair + horz_pair) + west + east) / 12.0;
        float blend = saturate(abs(neighbourhood - mid) / contrast);
        float smooth_blend = (3.0 - 2.0 * blend) * blend * blend;
        float shift = max(span_shift, smooth_blend * smooth_blend * 0.75);
        rgb = src.sample(smp, uv + normal * (shift * step)).rgb;
    }
    return float4(fx_curve(rgb, G), 1.0);
}

/* ---- bloom: bright parts at quarter size ---- */
fragment float4 fx_glow_pick(FxV in [[stage_in]], texture2d<float> src [[texture(0)]],
                             sampler smp [[sampler(0)]], constant FxParams& P [[buffer(0)]]) {
    float2 reach = 2.0 / P.view.zw;                 /* two full-size pixels */
    float3 sum = float3(0.0);
    for (int i = 0; i < 4; i++) {
        float2 dir = float2((i & 1) != 0 ? 1.0 : -1.0, (i & 2) != 0 ? 1.0 : -1.0);
        float3 c = src.sample(smp, in.uv + dir * reach).rgb;
        float top = max(c.r, max(c.g, c.b)), bottom = min(c.r, min(c.g, c.b));
        float chroma = top > 0.0 ? (top - bottom) / top : 0.0;
        float knee = 0.78 + (0.6 - 0.78) * chroma;   /* saturated colours start glowing earlier */
        sum += c * saturate((top - knee) / (1.0 - knee));
    }
    return float4(sum * 0.25, 1.0);
}

/* ---- bloom: one direction of the 9-tap Gaussian ---- */
fragment float4 fx_glow_spread(FxV in [[stage_in]], texture2d<float> src [[texture(0)]],
                               sampler smp [[sampler(0)]], constant FxParams& P [[buffer(0)]]) {
    const float wt[5] = { 0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216 };
    float2 stride = P.mixing.zw;
    float3 acc = src.sample(smp, in.uv).rgb * wt[0];
    for (int i = 1; i < 5; i++) {
        float2 o = stride * float(i);
        acc += (src.sample(smp, in.uv + o).rgb + src.sample(smp, in.uv - o).rgb) * wt[i];
    }
    return float4(acc, 1.0);
}

/* ---- ambient occlusion ---- */
static float fx_depth_at(depth2d<float, access::read> d, int2 p) {
    int2 last = int2(d.get_width(), d.get_height()) - 1;
    return d.read(uint2(clamp(p, int2(0), last)));
}
/* stored depth (D3D perspective, 0..1) -> distance, P.view.xy = near, far */
static float fx_distance(depth2d<float, access::read> d, int2 p, float2 nf) {
    return nf.x / max(1.0 - fx_depth_at(d, p) * (1.0 - nf.x / nf.y), 1e-6);
}

constant uchar fx_dither[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };

fragment float fx_occlusion(FxV in [[stage_in]], depth2d<float, access::read> dep [[texture(0)]],
                            constant FxParams& P [[buffer(0)]]) {
    float2 full = P.view.zw;
    float2 half_size = max(floor(full * 0.5), 1.0);
    int2 c = int2((in.pos.xy / half_size) * full);      /* the full-size texel under this pixel */
    if (fx_depth_at(dep, c) >= 0.99999)
        return 1.0;                                     /* sky */
    float2 nf = P.view.xy;
    float z = fx_distance(dep, c, nf);
    float2 back = float2(z - fx_distance(dep, c - int2(1, 0), nf), z - fx_distance(dep, c - int2(0, 1), nf));
    float2 fwd = float2(fx_distance(dep, c + int2(1, 0), nf) - z, fx_distance(dep, c + int2(0, 1), nf) - z);
    float2 slope = select(fwd, back, abs(back) < abs(fwd));   /* the flatter side */
    float radius = P.occ.y, fade_far = P.occ.z;
    float reach = clamp(radius * full.y / z, 3.0, 0.06 * full.y);
    if (z > fade_far)
        return 1.0;
    uint2 cell = uint2(in.pos.xy) & 3u;
    float spin = (float(fx_dither[cell.y * 4 + cell.x]) + 0.5) / 16.0 * 6.2832;
    float bias = 0.004 * z + 0.02, falloff = 2.0 * radius, hidden = 0.0;
    for (int i = 0; i < 12; i++) {
        float a = spin + float(i) * 2.39996;              /* golden angle spiral */
        float2 o = float2(cos(a), sin(a)) * reach * sqrt((float(i) + 0.5) / 12.0);
        float behind = (z + o.x * slope.x + o.y * slope.y) - fx_distance(dep, c + int2(o), nf);
        hidden += (behind >= bias ? 1.0 : 0.0) * saturate(1.0 - (behind - bias) / falloff);
    }
    float fade = 1.0 - smoothstep(0.5 * fade_far, fade_far, z);
    return saturate(1.0 - P.occ.x * fade * hidden / 12.0);
}

/* 4x4 average of the raw term, weighted by depth likeness (keeps edges) */
fragment float fx_occlusion_smooth(FxV in [[stage_in]], depth2d<float, access::read> dep [[texture(0)]],
                                   texture2d<float, access::read> raw [[texture(1)]],
                                   constant FxParams& P [[buffer(0)]]) {
    int2 h = int2(in.pos.xy);
    int2 last = int2(raw.get_width(), raw.get_height()) - 1;
    float z0 = fx_distance(dep, 2 * h + 1, P.view.xy);
    float tol = 0.05 * z0 + 0.1, sum = 0.0, wsum = 0.0;
    for (int j = -2; j < 2; j++)
        for (int i = -2; i < 2; i++) {
            int2 q = clamp(h + int2(i, j), int2(0), last);
            float w = saturate(1.0 - abs(fx_distance(dep, 2 * q + 1, P.view.xy) - z0) / tol);
            sum += raw.read(uint2(q)).r * w;
            wsum += w;
        }
    return wsum > 0.0 ? sum / wsum : 1.0;
}

/* ---- composite into the scene surface ---- */
fragment float4 fx_merge(FxV in [[stage_in]], texture2d<float> scene [[texture(0)]],
                         texture2d<float> occ [[texture(1)]], texture2d<float> glow [[texture(2)]],
                         sampler smp [[sampler(0)]], constant FxParams& P [[buffer(0)]]) {
    float4 c = scene.sample(smp, in.uv);
    float v = occ.sample(smp, in.uv).r;
    if (P.occ.w > 0.5)
        return float4(v, v, v, c.a);
    float k = P.mixing.y;
    float lit = smoothstep(0.55, 0.9, fx_luma(c.rgb));   /* lit and emissive pixels stay as they are */
    float shade = 1.0 + (v - 1.0) * k * (1.0 - lit);
    return float4(c.rgb * shade + glow.sample(smp, in.uv).rgb * P.mixing.x * k, c.a);
}
);

/* FPS counter pipeline: its own library, so it does not depend on the effects source. */
static const char *const kCounterMsl =
"#include <metal_stdlib>\nusing namespace metal;\n"
MSL(
/* ---- FPS counter: solid rectangles in drawable pixels ---- */
struct SolidOut { float4 pos [[position]]; };
vertex SolidOut solid_vs(uint vid [[vertex_id]], constant float4& r [[buffer(0)]],
                         constant float2& vp [[buffer(1)]]) {
    float2 q = float2((vid & 1) != 0 ? 1.0 : 0.0, (vid & 2) != 0 ? 1.0 : 0.0);
    float2 px = r.xy + q * r.zw;
    SolidOut o;
    o.pos = float4(px.x / vp.x * 2.0 - 1.0, 1.0 - px.y / vp.y * 2.0, 0.0, 1.0);
    return o;
}
fragment float4 solid_fs(SolidOut in [[stage_in]], constant float4& col [[buffer(0)]]) {
    return col;
}
);

/* ======================================================================
 * State
 * ====================================================================== */

typedef struct { float view[4], occ[4], mixing[4]; } FxParams;   /* FxParams in kFxMsl */

static NvPostHost s_host;
static int s_inited;

/* Pipelines, all built by nv2a_post_init. */
static struct {
    id<MTLRenderPipelineState> grade, edges;                    /* present, BGRA8 */
    id<MTLRenderPipelineState> glow_pick, glow_spread;          /* RGBA16F */
    id<MTLRenderPipelineState> occlusion, occlusion_smooth;     /* R8 */
    id<MTLRenderPipelineState> merge;                           /* BGRA8 */
    id<MTLRenderPipelineState> solid;                           /* FPS counter */
    int present_ok, scene_ok;
} s_pipe;

/* Settings: NFSU2_GAMMA, NFSU2_AO, NFSU2_BLOOM, NFSU2_POST_DEBUG, NFSU2_AO_NEAR/FAR/FADE. */
static struct {
    int stale;
    float curve[4];                     /* exponent, tint r g b */
    int occlusion, debug;
    float bloom;
    float near_z, far_z, fade_far;
} s_cfg = { 1, { 1, 1, 1, 1 }, 0, 0, 0.35f, 0.5f, 10000.0f, 60.0f };

/* Scene detection (one run a frame, on the main 3D surface) and the fade-in. */
typedef struct {
    int set;
    NvPostSurf surf;
    NvPostDepth depth;
    uint32_t draws;
} SceneCandidate;

static struct {
    SceneCandidate cand;
    int ran;                            /* this frame */
    int live;                           /* ran recently: the lower threshold applies */
    uint32_t quiet;                     /* frames without a run while live */
    float fade_in;                      /* k: 0 -> 1 in 20 frames */
    uint32_t presented_w;               /* stored width presented at the previous flip */
    uint32_t flips, runs;
} s_scene;

/* Work textures, made again only when the scene size changes. */
static struct {
    id<MTLTexture> copy;                /* BGRA8, full size */
    id<MTLTexture> occ_raw, occ_soft;   /* R8, half size */
    id<MTLTexture> glow_a, glow_b;      /* RGBA16F, quarter size */
} s_work;

/* ======================================================================
 * Settings
 * ====================================================================== */

void nv2a_post_reload(void) { s_cfg.stale = 1; }

static void env_float(const char *name, float *v)
{
    const char *e = getenv(name);
    if (e && *e)
        *v = (float)strtod(e, NULL);
}

static void load_settings(void)
{
    const char *gamma = getenv("NFSU2_GAMMA"), *ao = getenv("NFSU2_AO"), *bloom = getenv("NFSU2_BLOOM");
    const char *dbg = getenv("NFSU2_POST_DEBUG");
    static const float curves[3][4] = {
        { 1.0f, 1.0f, 1.0f, 1.0f },                 /* original */
        { 2.2f / 2.5f, 1.0f, 1.0f, 1.0f },          /* modern: brighter */
        { 2.5f / 2.2f, 1.0f, 0.97f, 0.90f },        /* warm */
    };
    int pick = !gamma ? 0 : !strcmp(gamma, "modern") ? 1 : !strcmp(gamma, "warm") ? 2 : 0;
    float b = bloom ? (float)strtod(bloom, NULL) : 0.35f;

    s_cfg.stale = 0;
    memcpy(s_cfg.curve, curves[pick], sizeof s_cfg.curve);
    s_cfg.occlusion = ao && ao[0] == '1';
    s_cfg.bloom = b < 0.0f ? 0.0f : b > 1.0f ? 1.0f : b;
    s_cfg.debug = dbg && dbg[0] == '1';
    env_float("NFSU2_AO_NEAR", &s_cfg.near_z);
    env_float("NFSU2_AO_FAR", &s_cfg.far_z);
    env_float("NFSU2_AO_FADE", &s_cfg.fade_far);
    fprintf(stderr, "[post] gamma %s, ambient occlusion %s, bloom %.2f%s\n",
            s_cfg.curve[0] == 1.0f ? "original" : s_cfg.curve[0] < 1.0f ? "modern" : "warm",
            s_cfg.occlusion ? "on" : "off", s_cfg.bloom, s_cfg.debug ? " (debug: occlusion only)" : "");
}

static int curve_is_identity(void)
{
    return s_cfg.curve[0] == 1.0f && s_cfg.curve[1] == 1.0f && s_cfg.curve[2] == 1.0f && s_cfg.curve[3] == 1.0f;
}

static int scene_effects_wanted(void) { return s_cfg.occlusion || s_cfg.bloom > 0.0f; }

/* ======================================================================
 * Setup
 * ====================================================================== */

static id<MTLRenderPipelineState> build_pipe(id<MTLLibrary> lib, const char *label, const char *vfn,
                                              const char *ffn, MTLPixelFormat fmt)
{
    MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
    NSError *err = nil;
    id<MTLRenderPipelineState> p = nil;
    d.vertexFunction = [lib newFunctionWithName:@(vfn)];
    d.fragmentFunction = [lib newFunctionWithName:@(ffn)];
    d.colorAttachments[0].pixelFormat = fmt;
    if (d.vertexFunction && d.fragmentFunction)
        p = [s_host.dev newRenderPipelineStateWithDescriptor:d error:&err];
    if (!p)
        PLOG("post pipeline %s: %s\n", label, err ? err.localizedDescription.UTF8String : "function missing");
    return p;
}

static id<MTLLibrary> build_lib(const char *src, const char *label)
{
    NSError *err = nil;
    id<MTLLibrary> lib = [s_host.dev newLibraryWithSource:@(src) options:s_host.copts error:&err];
    if (!lib)
        PLOG("%s shaders: %s\n", label, err.localizedDescription.UTF8String);
    return lib;
}

void nv2a_post_init(const NvPostHost *h)
{
    id<MTLLibrary> lib;
    s_host = *h;
    s_inited = 1;
    load_settings();

    if ((lib = build_lib(kCounterMsl, "counter")))
        s_pipe.solid = build_pipe(lib, "counter", "solid_vs", "solid_fs", MTLPixelFormatBGRA8Unorm);

    if (!(lib = build_lib(kFxMsl, "post")))
        return;                         /* effects stay off; the present copies plain */
    s_pipe.grade = build_pipe(lib, "gamma", "fx_quad", "fx_grade", MTLPixelFormatBGRA8Unorm);
    s_pipe.edges = build_pipe(lib, "fxaa", "fx_quad", "fx_smooth_edges", MTLPixelFormatBGRA8Unorm);
    s_pipe.present_ok = s_pipe.grade && s_pipe.edges;
    s_pipe.glow_pick = build_pipe(lib, "bright", "fx_quad", "fx_glow_pick", MTLPixelFormatRGBA16Float);
    s_pipe.glow_spread = build_pipe(lib, "blur", "fx_quad", "fx_glow_spread", MTLPixelFormatRGBA16Float);
    s_pipe.occlusion = build_pipe(lib, "ao", "fx_quad", "fx_occlusion", MTLPixelFormatR8Unorm);
    s_pipe.occlusion_smooth = build_pipe(lib, "ao blur", "fx_quad", "fx_occlusion_smooth", MTLPixelFormatR8Unorm);
    s_pipe.merge = build_pipe(lib, "composite", "fx_quad", "fx_merge", MTLPixelFormatBGRA8Unorm);
    s_pipe.scene_ok = s_pipe.glow_pick && s_pipe.glow_spread && s_pipe.occlusion && s_pipe.occlusion_smooth
                      && s_pipe.merge;
}

/* ======================================================================
 * Present: gamma, FXAA, crop
 * ====================================================================== */

int nv2a_post_fxaa_on(void)
{
    static int allowed = -1;
    if (allowed < 0) {
        const char *e = getenv("RECOMP_VK_FXAA");
        allowed = !(e && *e == '0');
    }
    return allowed && nv2a_vk_fxaa && s_pipe.present_ok;
}

void nv2a_post_bind_copy(id<MTLRenderCommandEncoder> e, int force_fxaa)
{
    id<MTLRenderPipelineState> p = nil;
    if (!s_pipe.present_ok)
        return;
    if (force_fxaa || nv2a_post_fxaa_on())
        p = s_pipe.edges;
    else if (!curve_is_identity())
        p = s_pipe.grade;
    if (!p)
        return;                         /* the plain copy already set stays */
    [e setRenderPipelineState:p];
    [e setFragmentBytes:s_cfg.curve length:sizeof s_cfg.curve atIndex:0];
}

/* Picture row "Fill (cut the sides)" = NFSU2_SCREEN=crop, the default on a Mac
 * when the variable is unset (NFSU1's menu always sets it). */
static int sides_cut_wanted(void)
{
    static int want = -1;
    if (want < 0) {
        const char *e = getenv("NFSU2_SCREEN");
        want = e ? !strcmp(e, "crop") : 1;
    }
    return want;
}

int nv2a_post_crop(double ww, double wh, double lw, double lh, uint32_t sw, uint32_t aa_sx,
                   double *u0, double *u1)
{
    static uint32_t movie_mark;
    static double logged_w, logged_h;
    static int logged;
    double screen = ww / wh, picture = lw / lh;
    int movie = nfsu2_movie_draws != movie_mark;
    int known_layout = (sw == 640 && aa_sx <= 1) || (sw == 1280 && aa_sx == 2 && !movie);

    movie_mark = nfsu2_movie_draws;
    if (logged < 8 && (ww != logged_w || wh != logged_h)) {
        logged++;
        logged_w = ww;
        logged_h = wh;
        fprintf(stderr, "[metal] drawable %.0fx%.0f (%.3f)\n", ww, wh, screen);
    }
    if (!sides_cut_wanted() || !(screen < picture - 0.01) || !known_layout) {
        nfsu2_hud_visible = 1.0f;
        return 0;
    }
    {
        double shown = screen / picture;   /* the part of the width that fits */
        nfsu2_hud_visible = (float)shown;
        *u0 = 0.5 - shown / 2.0;
        *u1 = 0.5 + shown / 2.0;
    }
    return 1;
}

/* ======================================================================
 * Scene effects
 * ====================================================================== */

static id<MTLTexture> work_tex(id<MTLTexture> have, MTLPixelFormat f, uint32_t w, uint32_t h)
{
    w = w ? w : 1;
    h = h ? h : 1;
    if (have && have.width == w && have.height == h)
        return have;
    return s_host.make_tex(f, w, h, MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget);
}

static id<MTLRenderCommandEncoder> open_target(id<MTLTexture> dst, int clear, const double rgba[4])
{
    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture = dst;
    rp.colorAttachments[0].loadAction = clear ? MTLLoadActionClear : MTLLoadActionDontCare;
    if (clear)
        rp.colorAttachments[0].clearColor = MTLClearColorMake(rgba[0], rgba[1], rgba[2], rgba[3]);
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    return [s_host.cmd() renderCommandEncoderWithDescriptor:rp];
}

static void fill_target(id<MTLTexture> dst, const double rgba[4])
{
    [open_target(dst, 1, rgba) endEncoding];
}

/* One full-screen pass of pipe into dst, reading inputs[0..n) at texture slots 0..n). */
static void fx_pass(id<MTLRenderPipelineState> pipe, id<MTLTexture> dst, const FxParams *P, int n,
                    id<MTLTexture> a, id<MTLTexture> b, id<MTLTexture> c)
{
    static const float whole[4] = { 0, 0, 1, 1 };
    id<MTLRenderCommandEncoder> e = open_target(dst, 0, NULL);
    id<MTLTexture> inputs[3] = { a, b, c };
    [e setRenderPipelineState:pipe];
    [e setVertexBytes:whole length:sizeof whole atIndex:0];
    [e setFragmentBytes:P length:sizeof *P atIndex:0];
    [e setFragmentSamplerState:s_host.linear atIndex:0];
    for (int i = 0; i < n; i++)
        [e setFragmentTexture:inputs[i] atIndex:i];
    [e drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
    [e endEncoding];
}

/* Bloom and ambient occlusion on the scene surface, in place:
 * copy -> AO (2 passes or a clear) -> bloom (bright + 4 blur passes, or a clear) -> composite. */
static void run_scene_effects(const NvPostSurf *s, const NvPostDepth *d)
{
    static const double white[4] = { 1, 1, 1, 1 }, black[4] = { 0, 0, 0, 1 };
    uint32_t w = s->w, h = s->h;
    uint32_t qw = w / 4 ? w / 4 : 1, qh = h / 4 ? h / 4 : 1;
    int with_ao = s_cfg.occlusion && d && d->tex && d->w == w && d->h == h;
    FxParams P = {
        { s_cfg.near_z, s_cfg.far_z, (float)w, (float)h },
        { with_ao ? 0.9f : 0.0f, 1.0f, s_cfg.fade_far, s_cfg.debug ? 1.0f : 0.0f },
        { s_cfg.bloom, s_scene.fade_in, 0.0f, 0.0f },
    };
    id<MTLBlitCommandEncoder> bl;

    s_work.copy = work_tex(s_work.copy, MTLPixelFormatBGRA8Unorm, w, h);
    s_work.occ_raw = work_tex(s_work.occ_raw, MTLPixelFormatR8Unorm, w / 2, h / 2);
    s_work.occ_soft = work_tex(s_work.occ_soft, MTLPixelFormatR8Unorm, w / 2, h / 2);
    s_work.glow_a = work_tex(s_work.glow_a, MTLPixelFormatRGBA16Float, qw, qh);
    s_work.glow_b = work_tex(s_work.glow_b, MTLPixelFormatRGBA16Float, qw, qh);
    if (!s_work.copy || !s_work.occ_raw || !s_work.occ_soft || !s_work.glow_a || !s_work.glow_b) {
        PLOG("post textures: allocation failed, effects off\n");
        s_pipe.scene_ok = 0;
        return;
    }

    s_host.end_pass();
    s_host.end_blit();
    bl = s_host.blit();
    [bl copyFromTexture:s->tex toTexture:s_work.copy];
    s_host.end_blit();

    if (with_ao) {
        fx_pass(s_pipe.occlusion, s_work.occ_raw, &P, 1, d->tex, nil, nil);
        fx_pass(s_pipe.occlusion_smooth, s_work.occ_soft, &P, 2, d->tex, s_work.occ_raw, nil);
    } else {
        fill_target(s_work.occ_soft, white);
    }

    if (s_cfg.bloom > 0.0f) {
        fx_pass(s_pipe.glow_pick, s_work.glow_a, &P, 1, s_work.copy, nil, nil);
        for (int reach = 1; reach <= 2; reach++) {        /* a -> b across, b -> a down; twice */
            P.mixing[2] = (float)reach / (float)qw;
            P.mixing[3] = 0.0f;
            fx_pass(s_pipe.glow_spread, s_work.glow_b, &P, 1, s_work.glow_a, nil, nil);
            P.mixing[2] = 0.0f;
            P.mixing[3] = (float)reach / (float)qh;
            fx_pass(s_pipe.glow_spread, s_work.glow_a, &P, 1, s_work.glow_b, nil, nil);
        }
        P.mixing[2] = P.mixing[3] = 0.0f;
    } else {
        fill_target(s_work.glow_a, black);
    }

    fx_pass(s_pipe.merge, s->tex, &P, 3, s_work.copy, s_work.occ_soft, s_work.glow_a);
    (*s->gen)++;                        /* copies made from the surface refresh */
    s_scene.runs++;
}

/* Per draw, before its pass. A depth-tested draw votes for its surface as the
 * scene (a surface as wide as the last presented one, nearly: reflection maps
 * are narrower); the first draw without depth testing after enough votes is the
 * HUD, and the effects run on the scene just before it. */
int nv2a_post_scene_active(void)
{
    return s_inited && s_pipe.scene_ok && !s_scene.ran && scene_effects_wanted();
}

void nv2a_post_scene_draw(const NvPostSurf *s, const NvPostDepth *d, const uint32_t *regs)
{
    SceneCandidate *c = &s_scene.cand;
    if (!nv2a_post_scene_active())
        return;
    if (d && d->tex && regs[0x30C / 4]) {              /* SET_DEPTH_TEST_ENABLE */
        if (c->set && c->surf.key == s->key) {
            c->draws++;
            c->surf = *s;
            c->depth = *d;
        } else if (c->draws < 150 && (uint64_t)s->w * 10 >= (uint64_t)s_scene.presented_w * 9) {
            c->set = 1;
            c->surf = *s;
            c->depth = *d;
            c->draws = 1;
        }
        return;
    }
    if (!c->set || c->draws < (s_scene.live ? 60u : 150u))
        return;
    if (!s_scene.live) {
        s_scene.live = 1;
        s_scene.fade_in = 0.0f;
    }
    run_scene_effects(&c->surf, &c->depth);
    s_scene.ran = 1;
}

void nv2a_post_flip(const NvPostSurf *presented)
{
    if (!s_inited)
        return;
    if (s_cfg.stale)
        load_settings();
    if (!scene_effects_wanted())
        s_work.copy = s_work.occ_raw = s_work.occ_soft = s_work.glow_a = s_work.glow_b = nil;   /* free them */
    if (++s_scene.flips % 600 == 0 && scene_effects_wanted()) {
        fprintf(stderr, "[post] scene effects ran in %u of the last 600 frames\n", s_scene.runs);
        s_scene.runs = 0;
    }
    s_scene.presented_w = presented ? presented->w : 0;
    if (s_scene.ran) {
        s_scene.fade_in = fminf(1.0f, s_scene.fade_in + 0.05f);
        s_scene.quiet = 0;
    } else if (s_scene.live && ++s_scene.quiet > 30) {
        s_scene.live = 0;
    }
    s_scene.cand = (SceneCandidate){ 0 };
    s_scene.ran = 0;
}

/* ======================================================================
 * FPS counter
 * ====================================================================== */

/* 3x5 digits, one row of 3 bits per line, top line first (bit 2 = left column). */
static const uint8_t kDigits[10][5] = {
    { 7, 5, 5, 5, 7 }, { 2, 6, 2, 2, 7 }, { 7, 1, 7, 4, 7 }, { 7, 1, 7, 1, 7 }, { 5, 5, 7, 1, 1 },
    { 7, 4, 7, 1, 7 }, { 7, 4, 7, 5, 7 }, { 7, 1, 1, 1, 1 }, { 7, 5, 7, 5, 7 }, { 7, 5, 7, 1, 7 },
};

static void counter_rect(id<MTLRenderCommandEncoder> e, float x, float y, float w, float h, const float *rgba)
{
    float r[4] = { x, y, w, h };
    [e setVertexBytes:r length:sizeof r atIndex:0];
    [e setFragmentBytes:rgba length:16 atIndex:0];
    [e drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
}

/* One number (0..999) as digits from (x, y), cell c. */
static void counter_number(id<MTLRenderCommandEncoder> e, unsigned v, float x, float y, float c, const float *rgba)
{
    char txt[8];
    int n = snprintf(txt, sizeof txt, "%u", v > 999 ? 999 : v);
    for (int i = 0; i < n; i++) {
        const uint8_t *g = kDigits[txt[i] - '0'];
        for (int row = 0; row < 5; row++)
            for (int col = 0; col < 3; col++)
                if (g[row] & (4 >> col))
                    counter_rect(e, x + (4 * i + col) * c, y + row * c, c, c, rgba);
    }
}

/* Measured at every present, shown or not: frames and the worst interval over windows of >= 1 s. */
static struct {
    double last, window_start, worst_ms;
    unsigned frames, shown_fps, shown_worst;
    int forced;                         /* NFSU2_FPS_COUNTER=1 */
} s_counter = { .forced = -1 };

void nv2a_post_fps_counter(id<MTLCommandBuffer> cb, id<MTLTexture> dst)
{
    double now = CACurrentMediaTime();
    if (s_counter.forced < 0) {
        const char *e = getenv("NFSU2_FPS_COUNTER");
        s_counter.forced = e && e[0] == '1';
        s_counter.window_start = now;
    }
    if (s_counter.last > 0.0) {
        double ms = (now - s_counter.last) * 1000.0;
        if (ms > s_counter.worst_ms)
            s_counter.worst_ms = ms;
        s_counter.frames++;
    }
    s_counter.last = now;
    if (now - s_counter.window_start >= 1.0) {
        s_counter.shown_fps = (unsigned)lround(s_counter.frames / (now - s_counter.window_start));
        s_counter.shown_worst = (unsigned)lround(s_counter.worst_ms);
        s_counter.frames = 0;
        s_counter.worst_ms = 0.0;
        s_counter.window_start = now;
    }
    if (!(nv2a_mtl_fps_overlay || s_counter.forced) || !s_pipe.solid || !cb || !dst)
        return;
    {
        MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
        id<MTLRenderCommandEncoder> e;
        float H = (float)dst.height, c = fmaxf(2.0f, floorf(H / 120.0f)), o = floorf(0.03f * H);
        float vp[2] = { (float)dst.width, H };
        static const float back[4] = { 0.0f, 0.0f, 0.0f, 0.6f }, white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        static const float good[4] = { 0.2f, 1.0f, 0.3f, 1.0f }, fair[4] = { 1.0f, 0.8f, 0.2f, 1.0f },
                           poor[4] = { 1.0f, 0.25f, 0.2f, 1.0f };
        unsigned fps = s_counter.shown_fps;
        s_host.end_pass();
        s_host.end_blit();
        rp.colorAttachments[0].texture = dst;
        rp.colorAttachments[0].loadAction = MTLLoadActionLoad;
        rp.colorAttachments[0].storeAction = MTLStoreActionStore;
        e = [cb renderCommandEncoderWithDescriptor:rp];
        [e setRenderPipelineState:s_pipe.solid];
        [e setVertexBytes:vp length:sizeof vp atIndex:1];
        counter_rect(e, o - c, o - c, 15 * c, 15 * c, back);
        counter_number(e, fps, o, o, c, fps >= 58 ? good : fps >= 45 ? fair : poor);
        counter_number(e, s_counter.shown_worst, o, o + 7 * c, c, white);
        [e endEncoding];
    }
}

/* ======================================================================
 * Render scale and square pixels
 * ====================================================================== */

static struct {
    int follow_drawable;                /* no Options value and no RECOMP_GL_SCALE: scale by window height */
    int square_seen, square_applied;    /* nv2a_vk_square as applied by the last surface rebuild */
} s_rs;

/* 480 title lines -> the drawable's height, 1x..4x. */
static double scale_for_height(double drawable_h)
{
    double k = drawable_h / 480.0;
    return k < 1.0 ? 1.0 : k > 4.0 ? 4.0 : k;
}

/* Square pixels: a widescreen title's 640-wide picture is stretched 4:3 -> 16:9
 * at render time instead of at present (NFSU2_SQUARE=0 never). */
static int square_pixels(void)
{
    static int allowed = -1, widescreen = -1;
    if (allowed < 0) {
        const char *e = getenv("NFSU2_SQUARE");
        allowed = !(e && e[0] == '0');
    }
    if (widescreen < 0)
        widescreen = xbox_video_widescreen() != 0;
    if (!s_rs.square_seen) {
        s_rs.square_seen = 1;
        s_rs.square_applied = nv2a_vk_square != 0;
    }
    return allowed && s_rs.square_applied && widescreen;
}

/* The render scale of one surface. 320x240 targets (the blur ring) render at
 * NFSU2_BLUR_SCALE (capped by the render scale) or, unset, half the render
 * scale when that is above 1; other small targets (under 512x384) at
 * NFSU2_OFFSCREEN_SCALE when it is lower than the render scale. */
static double scale_of_surface(uint32_t w, uint32_t h, double render)
{
    static int read;
    static double offscreen, ring;      /* ring < 0: unset */
    if (!read) {
        const char *e = getenv("NFSU2_OFFSCREEN_SCALE"), *b = getenv("NFSU2_BLUR_SCALE");
        read = 1;
        offscreen = e && *e ? strtod(e, NULL) : 1.0;
        if (offscreen > 0.0 && offscreen < 0.5)
            offscreen = 0.5;
        ring = b && *b ? strtod(b, NULL) : -1.0;
    }
    if (w == 320 && h == 240) {
        if (ring < 0.0 && render / 2.0 > 1.0)
            return render / 2.0;
        if (ring > 0.0)
            return ring < render ? ring : render;
    }
    if (offscreen > 0.0 && (w < 512 || h < 384) && offscreen < render)
        return offscreen;
    return render;
}

void nv2a_post_surface_dims(uint32_t w, uint32_t h, double scale, uint32_t max_dim,
                            uint32_t *pw, uint32_t *ph)
{
    double sc = scale_of_surface(w, h, scale);
    double widen = square_pixels() ? (w < 1280 ? 4.0 / 3.0 : 2.0 / 3.0) : 1.0;
    const uint32_t size[2] = { w, h };
    double factor[2] = { sc * widen, sc };
    uint32_t *out[2] = { pw, ph };
    for (int axis = 0; axis < 2; axis++) {
        double v;
        if (size[axis] * factor[axis] > max_dim)
            factor[axis] = (double)max_dim / size[axis];
        v = floor(size[axis] * factor[axis] + 0.5);
        *out[axis] = v < 1.0 ? 1 : (uint32_t)v;
    }
}

double nv2a_post_scale_start(double drawable_h, uint32_t max_dim)
{
    const char *env = getenv("RECOMP_GL_SCALE");
    int pct = nv2a_vk_scale_pct, from_options = pct >= 50, from_env = env && *env;
    double k = from_env ? strtod(env, NULL) : 1.0;
    const char *why = "RECOMP_GL_SCALE";

    s_rs.follow_drawable = !from_options && !from_env;
    if (s_rs.follow_drawable) {
        k = scale_for_height(drawable_h);
        why = "native";
    }
    if (from_options) {
        k = pct / 100.0;
        why = "Options -> Video";
    }
    if (k <= 0.0)
        k = 1.0;
    k = k < 0.5 ? 0.5 : k > 4.0 ? 4.0 : k;
    if (k != 1.0)
        PLOG("rendering at %gx (%s), surfaces up to %u\n", k, why, max_dim);
    return k;
}

int nv2a_post_scale_flip(double cur, double drawable_h, double *new_scale)
{
    int pct = nv2a_vk_scale_pct;
    double want = pct < 50 ? 0.0 : fmin(pct / 100.0, 4.0);
    if (want > 0.0)
        s_rs.follow_drawable = 0;       /* an Options value, for good */
    else if (s_rs.follow_drawable && drawable_h > 0.0)
        want = scale_for_height(drawable_h);
    if (want > 0.0 && fabs(want - cur) > 0.01) {
        *new_scale = want;
        return 1;
    }
    if (s_rs.square_seen && (nv2a_vk_square != 0) != s_rs.square_applied) {
        s_rs.square_applied = nv2a_vk_square != 0;
        *new_scale = cur;
        return 1;
    }
    return 0;
}

/* ======================================================================
 * Present pacing
 * ====================================================================== */

/* NFSU2_PRESENT: free = 0 (no display sync), sync = 1, anything else = 2
 * (display sync, each drawable shown for at least one display frame). */
int nv2a_post_pace_mode(void)
{
    static int mode = -1;
    if (mode < 0) {
        const char *e = getenv("NFSU2_PRESENT");
        mode = e && !strcmp(e, "free") ? 0 : e && !strcmp(e, "sync") ? 1 : 2;
    }
    return mode;
}

double nv2a_post_pace_hold(void)
{
    return xbox_vblank_period_us() < 16000 ? 1.0 / 120.0 : 1.0 / 60.0;
}

/* |phase error| of every shown frame, for the [present] line (the presented
 * handler adds, the frame-time report takes; different threads). */
static struct {
    pthread_mutex_t mu;
    double sum_us;
    unsigned count;
    long long max_us;
} s_pace_err = { PTHREAD_MUTEX_INITIALIZER, 0.0, 0, 0 };

static long long monotonic_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);     /* the kernel's vblank clock too */
    return (long long)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

/* Phase lock, on Metal's presented-handler thread: keep the emulated vblank a
 * fixed time (NFSU2_PRESENT_PHASE, 9000 us) after the display's refresh, so a
 * frame finished on time always makes the next refresh. Each shown drawable
 * gives the display's grid; an eighth of the phase error, at most 250 us, is
 * moved onto the next vblank. NFSU2_PRESENT_LOCK=0: off. */
void nv2a_post_pace_shown(double presented_time)
{
    static dispatch_once_t once;
    static long long phase_us;
    static int locked;
    long long period = xbox_vblank_period_us(), want, err, half, nudge;
    double grid;

    dispatch_once(&once, ^{
        const char *p = getenv("NFSU2_PRESENT_PHASE"), *l = getenv("NFSU2_PRESENT_LOCK");
        phase_us = p ? atoll(p) : 9000;
        locked = !(l && l[0] == '0');
    });
    if (!locked || presented_time <= 0.0 || period < 8000 || period > 17000)
        return;
    grid = (double)monotonic_us() - (CACurrentMediaTime() - presented_time) * 1e6;
    want = period < 16000 ? phase_us * period / 16667 : phase_us;   /* the same fraction at 120 Hz */
    err = (xbox_vblank_next_us() - (long long)grid - want) % period;
    if (err < 0)
        err += period;
    half = period / 2;
    if (err > half)
        err -= period;                  /* (-P/2, P/2]: positive = the vblank is late */
    pthread_mutex_lock(&s_pace_err.mu);
    s_pace_err.sum_us += (double)llabs(err);
    s_pace_err.count++;
    if (llabs(err) > s_pace_err.max_us)
        s_pace_err.max_us = llabs(err);
    pthread_mutex_unlock(&s_pace_err.mu);
    nudge = -err / 8;
    nudge = nudge < -250 ? -250 : nudge > 250 ? 250 : nudge;
    if (nudge)
        xbox_vblank_nudge(nudge);
}

void nv2a_post_pace_error_take(double *mean_ms, double *max_ms)
{
    pthread_mutex_lock(&s_pace_err.mu);
    *mean_ms = s_pace_err.count ? s_pace_err.sum_us / s_pace_err.count / 1000.0 : 0.0;
    *max_ms = s_pace_err.max_us / 1000.0;
    s_pace_err.sum_us = 0.0;
    s_pace_err.count = 0;
    s_pace_err.max_us = 0;
    pthread_mutex_unlock(&s_pace_err.mu);
}
