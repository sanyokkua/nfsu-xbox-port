/*
 * nv2a_post.h -- the picture effects of the Metal renderer, behind one interface.
 *
 * Copyright (c) 2026 sanyokkua and contributors. MIT.
 *
 * nv2a_metal.m calls these at fixed hook points and keeps no effect logic of
 * its own: gamma, FXAA, bloom, ambient occlusion, render scale, square pixels,
 * the 16:10 crop, the FPS counter and present pacing all live behind them.
 *
 * Phase 1 (this state): every function is empty, so the renderer builds and
 * runs with all effects off. Phase 2 replaces the inline stubs by nv2a_post.m.
 */
#ifndef NV2A_POST_H
#define NV2A_POST_H

#import <Metal/Metal.h>
#include <stdint.h>

/* What the effects need from the renderer, handed over once by nv2a_post_init. */
typedef struct {
    id<MTLDevice> dev;
    MTLCompileOptions *copts;
    id<MTLSamplerState> linear;                     /* bilinear, clamp to edge */
    id<MTLTexture> (*make_tex)(MTLPixelFormat fmt, uint32_t w, uint32_t h, MTLTextureUsage usage);
    void (*end_pass)(void);                         /* close the open render pass */
    void (*end_blit)(void);                         /* close the open blit pass */
    id<MTLBlitCommandEncoder> (*blit)(void);        /* the frame's blit encoder */
    id<MTLCommandBuffer> (*cmd)(void);              /* the frame's command buffer */
} NvPostHost;

/* A colour surface as the effects see it. */
typedef struct {
    const void *key;            /* identity, stable while the surface lives */
    id<MTLTexture> tex;
    uint32_t w, h;              /* stored size */
    uint32_t *gen;              /* the surface's change counter; the effects bump it */
} NvPostSurf;

typedef struct {
    id<MTLTexture> tex;         /* Depth32Float_Stencil8 with shader-read usage */
    uint32_t w, h;
} NvPostDepth;

/* ---- settings ---- */
static inline void nv2a_post_reload(void) {}
static inline void nv2a_post_init(const NvPostHost *h) { (void)h; }

/* ---- scene effects (bloom, ambient occlusion) ---- */
static inline void nv2a_post_scene_draw(const NvPostSurf *s, const NvPostDepth *d, const uint32_t *regs)
{ (void)s; (void)d; (void)regs; }
static inline void nv2a_post_flip(const NvPostSurf *presented) { (void)presented; }

/* ---- present: gamma and FXAA ---- */
static inline int nv2a_post_fxaa_on(void) { return 0; }
/* After the plain copy pipeline is set on e: swap in the gamma / FXAA one when due. */
static inline void nv2a_post_bind_copy(id<MTLRenderCommandEncoder> e, int force_fxaa)
{ (void)e; (void)force_fxaa; }
/* 16:10 crop: 1 and the uv columns u0..u1 when the picture is cut at the sides. */
static inline int nv2a_post_crop(double ww, double wh, double lw, double lh, uint32_t sw, uint32_t aa_sx,
                                 double *u0, double *u1)
{ (void)ww; (void)wh; (void)lw; (void)lh; (void)sw; (void)aa_sx; (void)u0; (void)u1; return 0; }
static inline void nv2a_post_fps_counter(id<MTLCommandBuffer> cb, id<MTLTexture> dst)
{ (void)cb; (void)dst; }

/* ---- render scale and square pixels ---- */
static inline void nv2a_post_stored_size(uint32_t w, uint32_t h, double scale, uint32_t max_dim,
                                         uint32_t *pw, uint32_t *ph)
{ *pw = (uint32_t)(w * scale + 0.5); *ph = (uint32_t)(h * scale + 0.5); if (!*pw) *pw = 1; if (!*ph) *ph = 1; }
static inline double nv2a_post_scale_start(double drawable_h, uint32_t max_dim)
{ (void)drawable_h; (void)max_dim; return 1.0; }
/* At every flip: 1 and *new_scale when the surfaces must be rebuilt. */
static inline int nv2a_post_scale_flip(double cur, double drawable_h, double *new_scale)
{ (void)cur; (void)drawable_h; (void)new_scale; return 0; }

/* ---- textures ---- */
static inline uint32_t nv2a_post_mip_levels(uint32_t title_levels, uint32_t w, uint32_t h, int is_2d_tiled)
{ (void)title_levels; (void)w; (void)h; (void)is_2d_tiled; return 1; }

/* ---- pacing: 0 free, 1 display sync, 2 display sync + minimum hold ---- */
static inline int nv2a_post_pace_mode(void) { return 0; }
static inline double nv2a_post_pace_hold(void) { return 0.0; }
static inline void nv2a_post_pace_shown(double presented_time) { (void)presented_time; }
static inline void nv2a_post_pace_error_take(double *mean_ms, double *max_ms) { *mean_ms = *max_ms = 0.0; }

#endif
