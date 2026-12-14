/*
 * nv2a_post.h -- the picture effects of the Metal renderer, behind one interface.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 sanyokkua and contributors
 *
 * nv2a_metal.m calls these at fixed hook points and keeps no effect logic of
 * its own: gamma, FXAA, bloom, ambient occlusion, render scale, square pixels,
 * the 16:10 crop, the FPS counter and present pacing all live behind them.
 *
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
void nv2a_post_reload(void);                    /* NFSU2_GAMMA / _AO / _BLOOM changed: read them again at the next flip */
void nv2a_post_init(const NvPostHost *h);       /* never fails: a broken shader turns the effects off */

/* ---- scene effects (bloom, ambient occlusion) ---- */
void nv2a_post_scene_draw(const NvPostSurf *s, const NvPostDepth *d, const uint32_t *regs);   /* every draw, before its pass */
void nv2a_post_flip(const NvPostSurf *presented);                                             /* every flip, after present */

/* ---- present: gamma, FXAA, crop, counter ---- */
int nv2a_post_fxaa_on(void);
/* After the plain copy pipeline is set on e: swap in the gamma / FXAA one when due. */
void nv2a_post_bind_copy(id<MTLRenderCommandEncoder> e, int force_fxaa);
/* 16:10 crop: 1 and the uv columns u0..u1 when the picture is cut at the sides. */
int nv2a_post_crop(double ww, double wh, double lw, double lh, uint32_t sw, uint32_t aa_sx,
                   double *u0, double *u1);
void nv2a_post_fps_counter(id<MTLCommandBuffer> cb, id<MTLTexture> dst);

/* ---- render scale and square pixels ---- */
/* Stored size of a w x h surface at render scale `scale` (per-surface scale, square pixels, size limit). */
void nv2a_post_surface_dims(uint32_t w, uint32_t h, double scale, uint32_t max_dim, uint32_t *pw, uint32_t *ph);
double nv2a_post_scale_start(double drawable_h, uint32_t max_dim);
/* At every flip: 1 and *new_scale when the surfaces must be rebuilt. */
int nv2a_post_scale_flip(double cur, double drawable_h, double *new_scale);

/* ---- textures ---- */
uint32_t nv2a_post_mip_levels(uint32_t title_levels, uint32_t w, uint32_t h, int is_2d_tiled);
#define NV2A_POST_SMP_NOMIP 0x40000u            /* sampler key bits owned by the effects */
#define NV2A_POST_SMP_ANISO_SHIFT 20
uint32_t nv2a_post_sampler_bits(uint32_t min_filter_field, int is_render_target, uint32_t tex_levels,
                                uint32_t tex_w, uint32_t title_w, int nearest);
void nv2a_post_sampler_apply(MTLSamplerDescriptor *d, uint32_t key);

/* ---- pacing: 0 free, 1 display sync, 2 display sync + minimum hold ---- */
int nv2a_post_pace_mode(void);
double nv2a_post_pace_hold(void);
void nv2a_post_pace_shown(double presented_time);
void nv2a_post_pace_error_take(double *mean_ms, double *max_ms);

#endif
