/*
 * nv2a_post.m -- the picture effects of the Metal renderer (see nv2a_post.h).
 *
 * Copyright (c) 2026 sanyokkua and contributors. MIT.
 *
 * Gamma, FXAA, bloom, ambient occlusion with the scene detection and fade,
 * render scale and square pixels, mip level choice and sampler policy, the
 * 16:10 crop, the FPS counter and present pacing. Written from a behaviour
 * description (formulas, constants, order of passes) and the public FXAA 3.11
 * algorithm; it shares no code with the renderer it replaced.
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

/* Renderer and game owned values (weak definitions live in nv2a_metal.m). */
extern volatile int nv2a_vk_scale_pct, nv2a_vk_fxaa, nv2a_vk_aniso, nv2a_vk_square;
extern volatile int nv2a_mtl_fps_overlay;
extern volatile float nfsu2_hud_visible;
extern volatile uint32_t nfsu2_movie_draws;
extern int xbox_video_widescreen(void);
extern void xbox_vblank_nudge(long long us);
extern long long xbox_vblank_period_us(void);
extern long long xbox_vblank_next_us(void);

#define PLOG(...) fprintf(stderr, "  [MTL] " __VA_ARGS__)

/* ======================================================================
 * Shaders
 * ====================================================================== */

#define MSL(...) #__VA_ARGS__

static const char *const kPostMsl =
"#include <metal_stdlib>\nusing namespace metal;\n"
MSL(
struct VOut { float4 pos [[position]]; float2 uv; };

/* Full-screen strip; r = (u0, v0, u1, v1) is the part of the source to show. */
vertex VOut post_vs(uint vid [[vertex_id]], constant float4& r [[buffer(0)]]) {
    float2 q = float2((vid & 1) != 0 ? 1.0 : 0.0, (vid & 2) != 0 ? 1.0 : 0.0);
    VOut o;
    o.pos = float4(q.x * 2.0 - 1.0, 1.0 - q.y * 2.0, 0.0, 1.0);
    o.uv = mix(r.xy, r.zw, q);
    return o;
}

/* ---- present: gamma and FXAA ---- */
/* G = (exponent, tint r, tint g, tint b) */
float3 grade(float3 c, constant float4& G) {
    return pow(max(c, float3(0.0)), float3(G.x)) * G.yzw;
}

fragment float4 gamma_fs(VOut in [[stage_in]], texture2d<float> t [[texture(0)]],
                         sampler s [[sampler(0)]], constant float4& G [[buffer(0)]]) {
    float4 c = t.sample(s, in.uv);
    return float4(grade(c.rgb, G), c.a);
}

float luma_of(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }

fragment float4 fxaa_fs(VOut in [[stage_in]], texture2d<float> t [[texture(0)]],
                        sampler s [[sampler(0)]], constant float4& G [[buffer(0)]]) {
    float2 r = float2(1.0 / float(t.get_width()), 1.0 / float(t.get_height()));
    float2 uv = in.uv;
    float3 cM = t.sample(s, uv).rgb;
    float M = luma_of(cM);
    float U = luma_of(t.sample(s, uv + float2(0.0, -r.y)).rgb);
    float D = luma_of(t.sample(s, uv + float2(0.0, r.y)).rgb);
    float L = luma_of(t.sample(s, uv + float2(-r.x, 0.0)).rgb);
    float R = luma_of(t.sample(s, uv + float2(r.x, 0.0)).rgb);
    float hi = max(M, max(max(U, D), max(L, R)));
    float lo = min(M, min(min(U, D), min(L, R)));
    float range = hi - lo;
    if (range < max(0.0312, 0.125 * hi))
        return float4(grade(cM, G), 1.0);

    float UL = luma_of(t.sample(s, uv + float2(-r.x, -r.y)).rgb);
    float UR = luma_of(t.sample(s, uv + float2(r.x, -r.y)).rgb);
    float DL = luma_of(t.sample(s, uv + float2(-r.x, r.y)).rgb);
    float DR = luma_of(t.sample(s, uv + float2(r.x, r.y)).rgb);
    float DU = D + U, LR = L + R;
    float leftC = DL + UL, downC = DL + DR, rightC = DR + UR, upC = UR + UL;
    float edgeH = abs(leftC - 2.0 * L) + 2.0 * abs(DU - 2.0 * M) + abs(rightC - 2.0 * R);
    float edgeV = abs(upC - 2.0 * U) + 2.0 * abs(LR - 2.0 * M) + abs(downC - 2.0 * D);
    bool hor = edgeH >= edgeV;

    float l1 = hor ? U : L, l2 = hor ? D : R;
    float g1 = l1 - M, g2 = l2 - M;
    bool first = abs(g1) >= abs(g2);
    float gradScaled = 0.25 * max(abs(g1), abs(g2));
    float stp = hor ? r.y : r.x;
    float avg;
    if (first) { stp = -stp; avg = 0.5 * (l1 + M); }
    else       { avg = 0.5 * (l2 + M); }

    float2 start = uv;
    if (hor) start.y += stp * 0.5; else start.x += stp * 0.5;
    float2 along = hor ? float2(r.x, 0.0) : float2(0.0, r.y);

    float2 p1 = start - along, p2 = start + along;
    float e1 = luma_of(t.sample(s, p1).rgb) - avg;
    float e2 = luma_of(t.sample(s, p2).rgb) - avg;
    bool done1 = abs(e1) >= gradScaled, done2 = abs(e2) >= gradScaled;
    if (!done1) p1 -= along;
    if (!done2) p2 += along;
    const float Q[8] = {0.0, 0.0, 1.0, 1.5, 2.0, 2.0, 4.0, 8.0};
    for (int k = 2; k <= 7 && !(done1 && done2); k++) {
        if (!done1) { e1 = luma_of(t.sample(s, p1).rgb) - avg; done1 = abs(e1) >= gradScaled; }
        if (!done2) { e2 = luma_of(t.sample(s, p2).rgb) - avg; done2 = abs(e2) >= gradScaled; }
        if (!done1) p1 -= along * Q[k];
        if (!done2) p2 += along * Q[k];
    }

    float d1 = hor ? (uv.x - p1.x) : (uv.y - p1.y);
    float d2 = hor ? (p2.x - uv.x) : (p2.y - uv.y);
    bool nearFirst = d1 < d2;
    float dNear = nearFirst ? d1 : d2;
    float eNear = nearFirst ? e1 : e2;
    float span = d1 + d2;
    float pixelOffset = 0.5 - dNear / span;
    if ((eNear < 0.0) == (M < avg)) pixelOffset = 0.0;

    float lumaAvg = (2.0 * (DU + LR) + leftC + rightC) / 12.0;
    float s1 = clamp(abs(lumaAvg - M) / range, 0.0, 1.0);
    float s2 = (3.0 - 2.0 * s1) * s1 * s1;
    float subpix = s2 * s2 * 0.75;
    float fin = max(pixelOffset, subpix);

    float2 at = uv;
    if (hor) at.y += fin * stp; else at.x += fin * stp;
    return float4(grade(t.sample(s, at).rgb, G), 1.0);
}

/* ---- scene effects ---- */
struct Scene {
    float nearZ, farZ, w, h;
    float strength, radius, debug, bloom;
    float fade, k;
    float2 step;
};

constant int kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

float lin_depth(float z, constant Scene& P) {
    return P.nearZ / max(1.0 - z * (1.0 - P.nearZ / P.farZ), 1e-6);
}
float depth_at(depth2d<float> d, int2 p) {
    int2 hi = int2(int(d.get_width()) - 1, int(d.get_height()) - 1);
    return d.read(uint2(clamp(p, int2(0), hi)));
}

fragment float4 bright_fs(VOut in [[stage_in]], texture2d<float> src [[texture(0)]],
                          sampler s [[sampler(0)]], constant Scene& P [[buffer(0)]]) {
    float2 d = float2(4.0 / P.w, 4.0 / P.h);
    float3 acc = float3(0.0);
    for (int i = 0; i < 4; i++) {
        float2 o = float2((i & 1) != 0 ? 0.5 : -0.5, (i & 2) != 0 ? 0.5 : -0.5) * d;
        float3 c = src.sample(s, in.uv + o).rgb;
        float m = max(c.r, max(c.g, c.b)), n = min(c.r, min(c.g, c.b));
        float sat = m > 0.0 ? (m - n) / m : 0.0;
        float thr = 0.78 + (0.6 - 0.78) * sat;
        float w = clamp((m - thr) / (1.0 - thr), 0.0, 1.0);
        acc += c * w;
    }
    return float4(acc * 0.25, 1.0);
}

fragment float4 blur_fs(VOut in [[stage_in]], texture2d<float> src [[texture(0)]],
                        sampler s [[sampler(0)]], constant Scene& P [[buffer(0)]]) {
    const float W[5] = {0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216};
    float3 acc = src.sample(s, in.uv).rgb * W[0];
    for (int i = 1; i <= 4; i++) {
        float2 o = P.step * float(i);
        acc += src.sample(s, in.uv + o).rgb * W[i];
        acc += src.sample(s, in.uv - o).rgb * W[i];
    }
    return float4(acc, 1.0);
}

fragment float4 ao_fs(VOut in [[stage_in]], depth2d<float> dep [[texture(0)]],
                      constant Scene& P [[buffer(0)]]) {
    int2 c = int2(in.uv * float2(P.w, P.h));
    float raw = depth_at(dep, c);
    if (raw >= 0.99999) return float4(1.0);
    float z = lin_depth(raw, P);
    float zl = lin_depth(depth_at(dep, c + int2(-1, 0)), P);
    float zr = lin_depth(depth_at(dep, c + int2(1, 0)), P);
    float zu = lin_depth(depth_at(dep, c + int2(0, -1)), P);
    float zd = lin_depth(depth_at(dep, c + int2(0, 1)), P);
    float gx = abs(z - zl) < abs(zr - z) ? (z - zl) : (zr - z);
    float gy = abs(z - zu) < abs(zd - z) ? (z - zu) : (zd - z);
    float rpx = clamp(P.radius * P.h / z, 3.0, 0.06 * P.h);
    if (z > P.fade) return float4(1.0);
    uint2 hp = uint2(in.pos.xy);
    int idx = kBayer[(hp.y & 3) * 4 + (hp.x & 3)];
    float a0 = (float(idx) + 0.5) / 16.0 * 6.2832;
    float occ = 0.0;
    for (int i = 0; i < 12; i++) {
        float t = (float(i) + 0.5) / 12.0;
        float a = a0 + float(i) * 2.39996;
        float2 o = float2(cos(a), sin(a)) * rpx * sqrt(t);
        int2 q = int2(float2(c) + o);
        float zs = lin_depth(depth_at(dep, q), P);
        float plane = z + o.x * gx + o.y * gy;
        float diff = plane - zs;
        float eps = 0.004 * z + 0.02;
        float rng = 2.0 * P.radius;
        occ += (diff >= eps ? 1.0 : 0.0) * clamp(1.0 - (diff - eps) / rng, 0.0, 1.0);
    }
    float fade = 1.0 - smoothstep(P.fade * 0.5, P.fade, z);
    return float4(clamp(1.0 - P.strength * fade * occ / 12.0, 0.0, 1.0));
}

fragment float4 aoblur_fs(VOut in [[stage_in]], depth2d<float> dep [[texture(0)]],
                          texture2d<float> ao [[texture(1)]], constant Scene& P [[buffer(0)]]) {
    int2 h = int2(in.pos.xy);
    int2 hs = int2(int(ao.get_width()), int(ao.get_height()));
    float z0 = lin_depth(depth_at(dep, h * 2 + 1), P);
    float acc = 0.0, ws = 0.0;
    for (int j = -2; j <= 1; j++)
        for (int i = -2; i <= 1; i++) {
            int2 q = clamp(h + int2(i, j), int2(0), hs - 1);
            float zq = lin_depth(depth_at(dep, q * 2 + 1), P);
            float w = clamp(1.0 - abs(zq - z0) / (0.05 * z0 + 0.1), 0.0, 1.0);
            acc += ao.read(uint2(q)).r * w;
            ws += w;
        }
    return float4(ws > 0.0 ? acc / ws : 1.0);
}

fragment float4 comp_fs(VOut in [[stage_in]], texture2d<float> src [[texture(0)]],
                        texture2d<float> ao [[texture(1)]], texture2d<float> bl [[texture(2)]],
                        sampler s [[sampler(0)]], constant Scene& P [[buffer(0)]]) {
    float4 c = src.sample(s, in.uv);
    float v = ao.sample(s, in.uv).r;
    float3 b = bl.sample(s, in.uv).rgb;
    if (P.debug > 0.5) return float4(v, v, v, c.a);
    float keep = smoothstep(0.55, 0.9, luma_of(c.rgb));
    float vv = 1.0 + (v - 1.0) * P.k * (1.0 - keep);
    return float4(c.rgb * vv + b * P.bloom * P.k, c.a);
}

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

typedef struct { float nearZ, farZ, w, h, strength, radius, debug, bloom, fade, k, step[2]; } SceneParams;

static struct {
    NvPostHost host;
    int inited, shaders_ok, present_ok, scene_ok, solid_ok;
    id<MTLRenderPipelineState> gamma_pipe, fxaa_pipe, bright_pipe, blur_pipe, ao_pipe, aoblur_pipe,
                               comp_pipe, solid_pipe;

    /* settings */
    int settings_dirty;
    float gamma[4];                     /* exponent, tint rgb */
    int ao_on, debug;
    float bloom;
    float ao_near, ao_far, ao_fade;

    /* scene effect state */
    id<MTLTexture> t_src, t_ao, t_aob, t_ping, t_pong;
    const void *cand;
    NvPostSurf cand_s;
    NvPostDepth cand_d;
    uint32_t cand_draws;
    int done, active, idle;
    float fade_k;
    uint32_t prev_w, frames, runs;
} g = { .settings_dirty = 1, .gamma = {1, 1, 1, 1}, .ao_near = 0.5f, .ao_far = 10000.0f, .ao_fade = 60.0f };

/* ======================================================================
 * Settings
 * ====================================================================== */

void nv2a_post_reload(void) { g.settings_dirty = 1; }

static void read_settings(void)
{
    const char *e;
    g.settings_dirty = 0;
    g.gamma[0] = g.gamma[1] = g.gamma[2] = g.gamma[3] = 1.0f;
    e = getenv("NFSU2_GAMMA");
    if (e && !strcmp(e, "modern")) {
        g.gamma[0] = 2.2f / 2.5f;
    } else if (e && !strcmp(e, "warm")) {
        g.gamma[0] = 2.5f / 2.2f; g.gamma[2] = 0.97f; g.gamma[3] = 0.90f;
    }
    e = getenv("NFSU2_AO");
    g.ao_on = e && e[0] == '1';
    e = getenv("NFSU2_BLOOM");
    g.bloom = e && *e ? (float)strtod(e, NULL) : 0.35f;
    g.bloom = g.bloom < 0.0f ? 0.0f : g.bloom > 1.0f ? 1.0f : g.bloom;
    e = getenv("NFSU2_POST_DEBUG");
    g.debug = e && e[0] == '1';
    if ((e = getenv("NFSU2_AO_NEAR")) && *e) g.ao_near = (float)strtod(e, NULL);
    if ((e = getenv("NFSU2_AO_FAR")) && *e) g.ao_far = (float)strtod(e, NULL);
    if ((e = getenv("NFSU2_AO_FADE")) && *e) g.ao_fade = (float)strtod(e, NULL);
    fprintf(stderr, "[post] gamma %s, ambient occlusion %s, bloom %.2f%s\n",
            g.gamma[0] == 1.0f ? "original" : g.gamma[0] < 1.0f ? "modern" : "warm",
            g.ao_on ? "on" : "off", g.bloom, g.debug ? " (debug: occlusion only)" : "");
}

/* ======================================================================
 * Setup
 * ====================================================================== */

static id<MTLRenderPipelineState> make_pipe(id<MTLLibrary> lib, const char *name, const char *vs,
                                             const char *fs, MTLPixelFormat fmt)
{
    MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
    NSError *err = nil;
    id<MTLRenderPipelineState> p;
    d.vertexFunction = [lib newFunctionWithName:[NSString stringWithUTF8String:vs]];
    d.fragmentFunction = [lib newFunctionWithName:[NSString stringWithUTF8String:fs]];
    d.colorAttachments[0].pixelFormat = fmt;
    p = d.vertexFunction && d.fragmentFunction ? [g.host.dev newRenderPipelineStateWithDescriptor:d error:&err] : nil;
    if (!p)
        PLOG("post pipeline %s: %s\n", name, err ? err.localizedDescription.UTF8String : "function missing");
    return p;
}

void nv2a_post_init(const NvPostHost *h)
{
    id<MTLLibrary> lib;
    NSError *err = nil;
    g.host = *h;
    g.inited = 1;
    read_settings();
    lib = [h->dev newLibraryWithSource:[NSString stringWithUTF8String:kPostMsl] options:h->copts error:&err];
    if (!lib) {
        PLOG("post shaders: %s\n", err.localizedDescription.UTF8String);   /* effects stay off */
        return;
    }
    g.shaders_ok = 1;
    g.gamma_pipe = make_pipe(lib, "gamma", "post_vs", "gamma_fs", MTLPixelFormatBGRA8Unorm);
    g.fxaa_pipe = make_pipe(lib, "fxaa", "post_vs", "fxaa_fs", MTLPixelFormatBGRA8Unorm);
    g.present_ok = g.gamma_pipe && g.fxaa_pipe;
    g.bright_pipe = make_pipe(lib, "bright", "post_vs", "bright_fs", MTLPixelFormatRGBA16Float);
    g.blur_pipe = make_pipe(lib, "blur", "post_vs", "blur_fs", MTLPixelFormatRGBA16Float);
    g.ao_pipe = make_pipe(lib, "ao", "post_vs", "ao_fs", MTLPixelFormatR8Unorm);
    g.aoblur_pipe = make_pipe(lib, "aoblur", "post_vs", "aoblur_fs", MTLPixelFormatR8Unorm);
    g.comp_pipe = make_pipe(lib, "composite", "post_vs", "comp_fs", MTLPixelFormatBGRA8Unorm);
    g.scene_ok = g.bright_pipe && g.blur_pipe && g.ao_pipe && g.aoblur_pipe && g.comp_pipe;
    g.solid_pipe = make_pipe(lib, "counter", "solid_vs", "solid_fs", MTLPixelFormatBGRA8Unorm);
    g.solid_ok = g.solid_pipe != nil;
}

/* ======================================================================
 * Present: gamma, FXAA, crop
 * ====================================================================== */

int nv2a_post_fxaa_on(void)
{
    static int env = -1;
    if (env < 0) {
        const char *e = getenv("RECOMP_VK_FXAA");
        env = !(e && *e == '0');
    }
    return env && nv2a_vk_fxaa && g.present_ok;
}

void nv2a_post_bind_copy(id<MTLRenderCommandEncoder> e, int force_fxaa)
{
    if (!g.present_ok) return;
    if (force_fxaa || nv2a_post_fxaa_on()) {
        [e setRenderPipelineState:g.fxaa_pipe];
        [e setFragmentBytes:g.gamma length:sizeof g.gamma atIndex:0];
    } else if (g.gamma[0] != 1.0f || g.gamma[2] != 1.0f || g.gamma[3] != 1.0f) {
        [e setRenderPipelineState:g.gamma_pipe];
        [e setFragmentBytes:g.gamma length:sizeof g.gamma atIndex:0];
    }
}

/* NFSU2_SCREEN=crop (default on a Mac when unset) cuts the sides of a picture
 * that is wider than the screen; fit letterboxes, fill stretches (renderer). */
static int crop_wanted(void)
{
    static int crop = -1;
    if (crop < 0) {
        const char *e = getenv("NFSU2_SCREEN");
        crop = e ? !strcmp(e, "crop") : 1;
    }
    return crop;
}

int nv2a_post_crop(double ww, double wh, double lw, double lh, uint32_t sw, uint32_t aa_sx,
                   double *u0, double *u1)
{
    static uint32_t movie_seen;
    static double seen_w, seen_h;
    static int said;
    uint32_t movie_now = nfsu2_movie_draws;
    int movie = movie_now != movie_seen;
    movie_seen = movie_now;
    if ((ww != seen_w || wh != seen_h) && said < 8) {
        said++;
        seen_w = ww; seen_h = wh;
        fprintf(stderr, "[metal] drawable %.0fx%.0f (%.3f)\n", ww, wh, ww / wh);
    }
    if (crop_wanted() && ww / wh < lw / lh - 0.01 &&
        ((sw == 640 && aa_sx <= 1) || (sw == 1280 && aa_sx == 2 && !movie))) {
        double vis = (ww / wh) / (lw / lh);
        nfsu2_hud_visible = (float)vis;
        *u0 = 0.5 - vis / 2.0;
        *u1 = 0.5 + vis / 2.0;
        return 1;
    }
    nfsu2_hud_visible = 1.0f;
    return 0;
}

/* ======================================================================
 * Scene effects
 * ====================================================================== */

static id<MTLTexture> need_tex(id<MTLTexture> t, MTLPixelFormat f, uint32_t w, uint32_t h)
{
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (t && t.width == w && t.height == h && t.pixelFormat == f)
        return t;
    return g.host.make_tex(f, w, h, MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget);
}

/* One full-screen pass into dst; tex[0..n) at texture slots, the parameters at fragment buffer 0. */
static void post_pass(id<MTLTexture> dst, id<MTLRenderPipelineState> pipe, id<MTLTexture> __strong *tex,
                      int n, const SceneParams *P)
{
    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    id<MTLRenderCommandEncoder> e;
    const float uvr[4] = {0, 0, 1, 1};
    rp.colorAttachments[0].texture = dst;
    rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    e = [g.host.cmd() renderCommandEncoderWithDescriptor:rp];
    [e setRenderPipelineState:pipe];
    [e setVertexBytes:uvr length:sizeof uvr atIndex:0];
    [e setFragmentBytes:P length:sizeof *P atIndex:0];
    for (int i = 0; i < n; i++)
        [e setFragmentTexture:tex[i] atIndex:i];
    [e setFragmentSamplerState:g.host.linear atIndex:0];
    [e drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
    [e endEncoding];
}

static void post_clear(id<MTLTexture> dst, double r, double gr, double b, double a)
{
    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture = dst;
    rp.colorAttachments[0].loadAction = MTLLoadActionClear;
    rp.colorAttachments[0].clearColor = MTLClearColorMake(r, gr, b, a);
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    [[g.host.cmd() renderCommandEncoderWithDescriptor:rp] endEncoding];
}

static void scene_run(const NvPostSurf *s, const NvPostDepth *d)
{
    uint32_t pw = s->w, ph = s->h, hw = pw / 2 ? pw / 2 : 1, hh = ph / 2 ? ph / 2 : 1;
    uint32_t qw = pw / 4 ? pw / 4 : 1, qh = ph / 4 ? ph / 4 : 1;
    int use_ao = g.ao_on && d && d->tex && d->w == pw && d->h == ph;
    int use_bloom = g.bloom > 0.0f;
    SceneParams P;
    id<MTLTexture> __strong in[3];
    id<MTLBlitCommandEncoder> bl;

    g.t_src = need_tex(g.t_src, MTLPixelFormatBGRA8Unorm, pw, ph);
    g.t_ao = need_tex(g.t_ao, MTLPixelFormatR8Unorm, hw, hh);
    g.t_aob = need_tex(g.t_aob, MTLPixelFormatR8Unorm, hw, hh);
    g.t_ping = need_tex(g.t_ping, MTLPixelFormatRGBA16Float, qw, qh);
    g.t_pong = need_tex(g.t_pong, MTLPixelFormatRGBA16Float, qw, qh);
    if (!g.t_src || !g.t_ao || !g.t_aob || !g.t_ping || !g.t_pong) {
        PLOG("post textures: allocation failed, effects off\n");
        g.scene_ok = 0;
        return;
    }
    g.host.end_pass();
    g.host.end_blit();
    bl = g.host.blit();
    [bl copyFromTexture:s->tex toTexture:g.t_src];
    g.host.end_blit();

    memset(&P, 0, sizeof P);
    P.nearZ = g.ao_near; P.farZ = g.ao_far; P.w = (float)pw; P.h = (float)ph;
    P.strength = use_ao ? 0.9f : 0.0f; P.radius = 1.0f; P.debug = g.debug ? 1.0f : 0.0f;
    P.bloom = g.bloom; P.fade = g.ao_fade; P.k = g.fade_k;

    if (use_ao) {
        in[0] = d->tex;
        post_pass(g.t_ao, g.ao_pipe, in, 1, &P);
        in[1] = g.t_ao;
        post_pass(g.t_aob, g.aoblur_pipe, in, 2, &P);
    } else {
        post_clear(g.t_aob, 1, 1, 1, 1);
    }
    if (use_bloom) {
        float sx = 1.0f / (float)qw, sy = 1.0f / (float)qh;
        in[0] = g.t_src;
        post_pass(g.t_ping, g.bright_pipe, in, 1, &P);
        for (int m = 1; m <= 2; m++) {
            in[0] = g.t_ping;
            P.step[0] = sx * m; P.step[1] = 0;
            post_pass(g.t_pong, g.blur_pipe, in, 1, &P);
            in[0] = g.t_pong;
            P.step[0] = 0; P.step[1] = sy * m;
            post_pass(g.t_ping, g.blur_pipe, in, 1, &P);
        }
    } else {
        post_clear(g.t_ping, 0, 0, 0, 1);
    }
    in[0] = g.t_src; in[1] = g.t_aob; in[2] = g.t_ping;
    P.step[0] = P.step[1] = 0;
    post_pass(s->tex, g.comp_pipe, in, 3, &P);
    (*s->gen)++;
    g.runs++;
}

void nv2a_post_scene_draw(const NvPostSurf *s, const NvPostDepth *d, const uint32_t *regs)
{
    int tested;
    if (!g.inited || !g.scene_ok || g.done)
        return;
    if (!g.ao_on && g.bloom <= 0.0f)
        return;
    tested = d && d->tex && regs[0x30C / 4] != 0;
    if (tested) {
        if (s->key == g.cand) {
            g.cand_draws++;
            g.cand_s = *s;
            g.cand_d = *d;
        } else if ((uint64_t)s->w * 10 >= 9ull * g.prev_w && g.cand_draws < 150) {
            g.cand = s->key;
            g.cand_s = *s;
            g.cand_d = *d;
            g.cand_draws = 1;
        }
        return;
    }
    if (g.cand && g.cand_draws >= (g.active ? 60u : 150u)) {
        if (!g.active) {
            g.active = 1;
            g.fade_k = 0.0f;
        }
        scene_run(&g.cand_s, &g.cand_d);
        g.done = 1;
    }
}

void nv2a_post_flip(const NvPostSurf *presented)
{
    if (!g.inited)
        return;
    g.frames++;
    if (g.frames % 600 == 0 && (g.ao_on || g.bloom > 0.0f)) {
        fprintf(stderr, "[post] scene effects ran in %u of the last 600 frames\n", g.runs);
        g.runs = 0;
    }
    g.prev_w = presented ? presented->w : 0;
    if (g.done) {
        g.fade_k = g.fade_k + 0.05f > 1.0f ? 1.0f : g.fade_k + 0.05f;
        g.idle = 0;
    } else if (g.active && ++g.idle > 30) {
        g.active = 0;
    }
    g.cand = NULL; g.cand_draws = 0; g.done = 0;
    g.cand_s = (NvPostSurf){0};
    g.cand_d = (NvPostDepth){0};
    if (g.settings_dirty)
        read_settings();
}

/* ======================================================================
 * FPS counter
 * ====================================================================== */

static void solid_rect(id<MTLRenderCommandEncoder> e, float x, float y, float w, float h, const float col[4])
{
    float r[4] = {x, y, w, h};
    [e setVertexBytes:r length:sizeof r atIndex:0];
    [e setFragmentBytes:col length:16 atIndex:0];
    [e drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
}

void nv2a_post_fps_counter(id<MTLCommandBuffer> cb, id<MTLTexture> dst)
{
    static const uint8_t font[10][5] = {
        {7,5,5,5,7}, {2,6,2,2,7}, {7,1,7,4,7}, {7,1,7,1,7}, {5,5,7,1,1},
        {7,4,7,1,7}, {7,4,7,5,7}, {7,1,1,1,1}, {7,5,7,5,7}, {7,5,7,1,7} };
    static double last_t, win_start, worst;
    static uint32_t frames, shown_fps, shown_worst;
    static int env_done;
    double now = CACurrentMediaTime();

    if (!env_done) {
        const char *e = getenv("NFSU2_FPS_COUNTER");
        env_done = 1;
        if (e && e[0] == '1') nv2a_mtl_fps_overlay = 1;
    }
    if (last_t > 0.0 && (now - last_t) * 1000.0 > worst)
        worst = (now - last_t) * 1000.0;
    last_t = now;
    frames++;
    if (win_start <= 0.0) win_start = now;
    if (now - win_start >= 1.0) {
        shown_fps = (uint32_t)lround(frames / (now - win_start));
        shown_worst = (uint32_t)lround(worst);
        frames = 0; worst = 0.0; win_start = now;
    }
    if (!nv2a_mtl_fps_overlay || !g.solid_ok)
        return;

    g.host.end_pass();
    g.host.end_blit();
    {
        MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
        id<MTLRenderCommandEncoder> e;
        float vp[2] = {(float)dst.width, (float)dst.height};
        float c = fmaxf(2.0f, floorf(vp[1] / 120.0f));
        float ox = 0.03f * vp[1], oy = 0.03f * vp[1];
        float bg[4] = {0, 0, 0, 0.6f};
        float white[4] = {1, 1, 1, 1};
        float fcol[4] = {0.2f, 1.0f, 0.3f, 1.0f};
        uint32_t vals[2];
        rp.colorAttachments[0].texture = dst;
        rp.colorAttachments[0].loadAction = MTLLoadActionLoad;
        rp.colorAttachments[0].storeAction = MTLStoreActionStore;
        e = [cb renderCommandEncoderWithDescriptor:rp];
        [e setRenderPipelineState:g.solid_pipe];
        [e setVertexBytes:vp length:sizeof vp atIndex:1];
        solid_rect(e, ox - c, oy - c, 15 * c, 15 * c, bg);
        if (shown_fps < 58) { fcol[0] = 1.0f; fcol[1] = 0.8f; fcol[2] = 0.2f; }
        if (shown_fps < 45) { fcol[0] = 1.0f; fcol[1] = 0.25f; fcol[2] = 0.2f; }
        vals[0] = shown_fps > 999 ? 999 : shown_fps;
        vals[1] = shown_worst > 999 ? 999 : shown_worst;
        for (int row = 0; row < 2; row++) {
            char txt[8];
            int n = snprintf(txt, sizeof txt, "%u", vals[row]);
            for (int i = 0; i < n; i++) {
                const uint8_t *gl = font[txt[i] - '0'];
                for (int y = 0; y < 5; y++)
                    for (int x = 0; x < 3; x++)
                        if (gl[y] & (4 >> x))
                            solid_rect(e, ox + (4 * i + x) * c, oy + (7 * row + y) * c, c, c,
                                       row ? white : fcol);
            }
        }
        [e endEncoding];
    }
}

/* ======================================================================
 * Render scale and square pixels
 * ====================================================================== */

static int s_native = 1;                /* no scale chosen anywhere: follow the drawable */
static int s_square_applied = -1;       /* nv2a_vk_square as applied (changes at a flip) */

static double native_scale(double drawable_h)
{
    double k = drawable_h / 480.0;
    return k < 1.0 ? 1.0 : k > 4.0 ? 4.0 : k;
}

static int square_active(void)
{
    static int allowed = -1;
    if (allowed < 0) {
        const char *e = getenv("NFSU2_SQUARE");
        allowed = xbox_video_widescreen() && !(e && *e == '0');
    }
    if (s_square_applied < 0)
        s_square_applied = !!nv2a_vk_square;
    return allowed && s_square_applied;
}

/* Surfaces smaller than the frame render at no more than NFSU2_OFFSCREEN_SCALE
 * (default 1); the 320x240 ones at NFSU2_BLUR_SCALE or half the render scale. */
static double surface_scale(uint32_t w, uint32_t h, double render)
{
    static double off = -1, blur = -2;
    if (off < 0) {
        const char *e = getenv("NFSU2_OFFSCREEN_SCALE");
        off = e && *e ? strtod(e, NULL) : 1.0;
        if (off > 0 && off < 0.5) off = 0.5;
    }
    if (w == 320 && h == 240) {
        if (blur == -2) {
            const char *e = getenv("NFSU2_BLUR_SCALE");
            blur = e && *e ? strtod(e, NULL) : -1.0;
        }
        if (blur < 0 && render * 0.5 > 1.0) return render * 0.5;
        if (blur > 0) return blur < render ? blur : render;
    }
    if (off > 0 && (w < 512 || h < 384) && off < render)
        return off;
    return render;
}

void nv2a_post_stored_size(uint32_t w, uint32_t h, double scale, uint32_t max_dim,
                           uint32_t *pw, uint32_t *ph)
{
    double sc = surface_scale(w, h, scale);
    double kx = sc * (square_active() ? (w < 1280 ? 4.0 / 3.0 : 2.0 / 3.0) : 1.0), ky = sc;
    if (w * kx > (double)max_dim) kx = (double)max_dim / w;
    if (h * ky > (double)max_dim) ky = (double)max_dim / h;
    *pw = (uint32_t)floor(w * kx + 0.5);
    *ph = (uint32_t)floor(h * ky + 0.5);
    if (!*pw) *pw = 1;
    if (!*ph) *ph = 1;
}

double nv2a_post_scale_start(double drawable_h, uint32_t max_dim)
{
    const char *e = getenv("RECOMP_GL_SCALE");
    int option = nv2a_vk_scale_pct >= 50;
    double k = e ? strtod(e, NULL) : 1.0;
    s_native = !option && !(e && *e);
    if (s_native && drawable_h > 0.0)
        k = native_scale(drawable_h);
    if (option)
        k = nv2a_vk_scale_pct / 100.0;
    if (!(k > 0.0)) k = 1.0;
    k = k < 0.5 ? 0.5 : k > 4.0 ? 4.0 : k;
    if (k != 1.0)
        PLOG("rendering at %gx (%s), surfaces up to %u\n", k,
             option ? "Options -> Video" : s_native ? "native" : "RECOMP_GL_SCALE", max_dim);
    return k;
}

int nv2a_post_scale_flip(double cur, double drawable_h, double *new_scale)
{
    int pct = nv2a_vk_scale_pct;
    double k = pct < 50 ? 0.0 : pct > 400 ? 4.0 : pct / 100.0;
    if (k > 0.0)
        s_native = 0;
    else if (s_native && drawable_h >= 1.0)
        k = native_scale(drawable_h);
    if (k > 0.0 && fabs(k - cur) > 0.01) {
        *new_scale = k;
        return 1;
    }
    if (s_square_applied >= 0 && s_square_applied != !!nv2a_vk_square) {
        s_square_applied = !!nv2a_vk_square;
        *new_scale = cur;
        return 1;
    }
    return 0;
}

/* ======================================================================
 * Mip levels and sampler policy
 * ====================================================================== */

uint32_t nv2a_post_mip_levels(uint32_t title_levels, uint32_t w, uint32_t h, int is_2d_tiled)
{
    static int on = -1;
    uint32_t most = 1;
    if (on < 0) {
        const char *e = getenv("RECOMP_VK_MIPS");
        on = !(e && *e == '0');
    }
    if (!on || !is_2d_tiled || title_levels < 1)
        return 1;
    for (uint32_t m = w > h ? w : h; m > 1; m >>= 1)
        most++;
    return title_levels > most ? most : title_levels;
}

/* Extra sampler key bits for a texture stage. nearest = the title asked for a
 * nearest min or mag filter. A title that asks for no mip mode (min filter
 * field <= 2) samples level 0 of a cached texture. Anisotropy only where the
 * sampler really reads mips: more than one level, mip filtering on, and no
 * nearest filter. */
uint32_t nv2a_post_sampler_bits(uint32_t min_filter_field, int is_render_target, uint32_t tex_levels,
                                uint32_t tex_w, uint32_t title_w, int nearest)
{
    static int nomip_rule = -1;
    uint32_t bits = 0;
    int mipped = tex_levels > 1;
    if (nomip_rule < 0) {
        const char *e = getenv("NFSU2_TITLE_NOMIP");
        nomip_rule = !(e && *e == '0');
    }
    if (nomip_rule && min_filter_field <= 2 && !is_render_target && mipped && tex_w <= title_w)
        bits |= NV2A_POST_SMP_NOMIP;
    if (!nearest && !is_render_target && mipped && !(bits & NV2A_POST_SMP_NOMIP)) {
        int an = nv2a_vk_aniso > 16 ? 16 : nv2a_vk_aniso;
        if (an > 1)
            bits |= (uint32_t)an << NV2A_POST_SMP_ANISO_SHIFT;
    }
    return bits;
}

void nv2a_post_sampler_apply(MTLSamplerDescriptor *d, uint32_t key)
{
    d.mipFilter = (key & NV2A_POST_SMP_NOMIP) ? MTLSamplerMipFilterNotMipmapped : MTLSamplerMipFilterLinear;
    if ((key >> NV2A_POST_SMP_ANISO_SHIFT) & 0x1F)
        d.maxAnisotropy = (key >> NV2A_POST_SMP_ANISO_SHIFT) & 0x1F;
}

/* ======================================================================
 * Present pacing
 * ====================================================================== */

static pthread_mutex_t s_pace_lock = PTHREAD_MUTEX_INITIALIZER;
static double s_err_sum, s_err_max;
static uint32_t s_err_n;

int nv2a_post_pace_mode(void)
{
    static int mode = -1;
    if (mode < 0) {
        const char *e = getenv("NFSU2_PRESENT");
        mode = !e || !*e ? 2 : !strcmp(e, "free") ? 0 : !strcmp(e, "sync") ? 1 : 2;
    }
    return mode;
}

double nv2a_post_pace_hold(void)
{
    return xbox_vblank_period_us() < 16000 ? 1.0 / 120.0 : 1.0 / 60.0;
}

/* The drawable was shown at presented_time (media clock, s): steer the emulated vblank
 * towards a fixed phase after that display refresh. */
void nv2a_post_pace_shown(double presented_time)
{
    static long long phase = -1;
    long long P = xbox_vblank_period_us(), grid, err, step;
    if (phase < 0) {
        const char *lock = getenv("NFSU2_PRESENT_LOCK");
        const char *ph = getenv("NFSU2_PRESENT_PHASE");
        phase = lock && *lock == '0' ? 1000000000LL : ph && *ph ? atoll(ph) : 9000;
    }
    if (nv2a_post_pace_mode() == 0 || phase >= 1000000000LL || P < 8000 || P > 17000)
        return;
    grid = (long long)(clock_gettime_nsec_np(CLOCK_MONOTONIC) / 1000)
         - (long long)((CACurrentMediaTime() - presented_time) * 1e6);
    err = (xbox_vblank_next_us() - grid - (P < 16000 ? phase * P / 16667 : phase)) % P;
    if (err > P / 2) err -= P;
    if (err <= -P / 2) err += P;
    step = -err / 8;
    step = step > 250 ? 250 : step < -250 ? -250 : step;
    if (step)
        xbox_vblank_nudge(step);
    pthread_mutex_lock(&s_pace_lock);
    s_err_sum += llabs(err);
    if (llabs(err) > s_err_max) s_err_max = (double)llabs(err);
    s_err_n++;
    pthread_mutex_unlock(&s_pace_lock);
}

void nv2a_post_pace_error_take(double *mean_ms, double *max_ms)
{
    pthread_mutex_lock(&s_pace_lock);
    *mean_ms = s_err_n ? s_err_sum / s_err_n / 1000.0 : 0.0;
    *max_ms = s_err_max / 1000.0;
    s_err_sum = s_err_max = 0.0;
    s_err_n = 0;
    pthread_mutex_unlock(&s_pace_lock);
}
