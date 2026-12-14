/*
 * mtl_shadergen.h -- NV2A vertex programs and register combiners to Metal Shading Language.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 sanyokkua and contributors
 *
 * Plain C, no Metal: the renderer compiles what this writes, the unit tests run it.
 *
 * Every generated source starts with the same prelude (the uniform blocks and the
 * vertex output). A vertex source defines `nv_vs`; a fragment source defines `nv_fs`.
 * Helpers the tests call directly: `nv_vprog` (the translated program: input
 * registers and constants in, output registers out), `nv_combine` (the combiners:
 * colours, stage results and fog in, the final colour out) and `nv_alpha_pass`.
 *
 * Bindings: vertex attribute a at [[attribute(a)]] (buffer a), the vertex uniform
 * block at buffer 16, transform constants at buffer 17 (192 float4 per instance).
 * Fragment uniform block at buffer 0, stage t's texture and sampler at index t.
 */
#ifndef MTL_SHADERGEN_H
#define MTL_SHADERGEN_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- the combiner key: every register that changes the generated fragment code ---- */
enum {
    NVSG_CK_COLOR_ICW = 0,      /* SET_COMBINER_COLOR_ICW[8]   0x0AC0 */
    NVSG_CK_COLOR_OCW = 8,      /* SET_COMBINER_COLOR_OCW[8]   0x1E40 */
    NVSG_CK_ALPHA_ICW = 16,     /* SET_COMBINER_ALPHA_ICW[8]   0x0260 */
    NVSG_CK_ALPHA_OCW = 24,     /* SET_COMBINER_ALPHA_OCW[8]   0x0AA0 */
    NVSG_CK_CONTROL = 32,       /* SET_COMBINER_CONTROL        0x1E60 */
    NVSG_CK_FINAL0 = 33,        /* SET_COMBINER_SPECULAR_FOG_CW0 0x0288 */
    NVSG_CK_FINAL1 = 34,        /* SET_COMBINER_SPECULAR_FOG_CW1 0x028C */
    NVSG_CK_STAGES = 35,        /* SET_SHADER_STAGE_PROGRAM    0x1E70 */
    NVSG_CK_STAGE_INPUT = 36,   /* SET_SHADER_OTHER_STAGE_INPUT 0x1E78 */
    NVSG_CK_WORDS = 37
};

typedef struct {
    uint32_t w[NVSG_CK_WORDS];
} NvsgCombiner;

/* Read the key out of the method shadow (regs[method / 4]). */
void nvsg_combiner_from_regs(const uint32_t *regs, NvsgCombiner *out);

/* Texture stage t (0..3): its shader mode (SET_SHADER_STAGE_PROGRAM, 5 bits). */
unsigned nvsg_stage_mode(const NvsgCombiner *k, int t);
/* What stage t binds: 0 nothing, 1 a 2D texture, 2 a cube texture. */
enum { NVSG_TEX_NONE = 0, NVSG_TEX_2D = 1, NVSG_TEX_CUBE = 2 };
int nvsg_stage_texture(const NvsgCombiner *k, int t);
/* Is stage t's result read by the combiners or by a later dependent stage? */
int nvsg_stage_is_read(const NvsgCombiner *k, int t);
/* Which earlier stage a dependent mode of stage t reads (t >= 1). */
int nvsg_stage_source(const NvsgCombiner *k, int t);

/* ---- vertex programs (4 dwords per slot) ---- */
/* Instructions from `start` up to and including FINAL (or the end of the slots). */
unsigned nvsg_vp_length(const uint32_t (*slots)[4], unsigned start, unsigned nslots);
/* A key for the program: 64-bit FNV-1a over its dwords, never 0. */
uint64_t nvsg_vp_hash(const uint32_t (*ins)[4], unsigned count);
/* Does the program write a constant (c[]) register? */
int nvsg_vp_writes_constants(const uint32_t (*ins)[4], unsigned count);

/* ---- text ---- */
typedef struct {
    char *s;
    size_t len, cap;
    int failed;                 /* out of memory */
} NvsgText;
void nvsg_text_free(NvsgText *t);

/* Vertex shader source. count 0: the shared fixed-function / pre-transformed
 * shader (the path is a uniform). Returns 0 on failure. */
int nvsg_vertex_msl(NvsgText *out, const uint32_t (*ins)[4], unsigned count);
/* Fragment shader source for a combiner key. atest_round: compare round(alpha * 255)
 * (else the unrounded value). Returns 0 on failure. */
int nvsg_fragment_msl(NvsgText *out, const NvsgCombiner *k, int atest_round);

/* ---- the uniform blocks, mirrored by the prelude (sizes checked by the tests) ---- */
typedef struct {
    float surf[4];      /* 2/W, 2/H, 1/zmax, vertex snap offset x */
    float m[4][4];      /* fixed-function composite, row i: clip[i] = dot(m[i], pos) */
    float vpoff[4];     /* viewport offset */
    float aa[4];        /* AA x, AA y, path (1 fixed function, 0 pre-transformed), vertex snap offset y */
    float opt[4];       /* per-vertex depth clamp (1) instead of per pixel, -, -, - */
} NvsgVertexUniforms;   /* 128 bytes */

typedef struct {
    float tscale[4][4]; /* texture coordinate scale per stage (x, y) */
    float c0[8][4];     /* SET_COMBINER_FACTOR0[i], rgba */
    float c1[8][4];     /* SET_COMBINER_FACTOR1[i], rgba */
    float fin0[4];      /* SET_SPECULAR_FOG_FACTOR0 */
    float fin1[4];      /* SET_SPECULAR_FOG_FACTOR1 */
    float fog[4];       /* SET_FOG_COLOR, rgba */
    float border[4][4]; /* SET_TEXTURE_BORDER_COLOR per stage, rgba */
    uint32_t bmask[4];  /* per stage: bit 0 s, bit 1 t address mode BORDER */
    float atest[4];     /* alpha function (0x200..0x207), reference 0..255 */
    float zcull[4];     /* clip-range cull on (1), min, max (z / zmax units) */
} NvsgFragmentUniforms; /* 480 bytes */

#ifdef __cplusplus
}
#endif
#endif
