/*
 * mtl_pipes.h -- shader programs and render pipelines of the Metal renderer: built off the
 * render thread, remembered on disk, all known ones built at start.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 sanyokkua and contributors
 *
 * Lookups are allocation-free hash probes. A miss starts an asynchronous compile and
 * returns nil: the caller skips that draw until the program or pipeline is ready (a few
 * frames at most, once per program per player: the next run builds it at start).
 *
 * The cache file (our own versioned format, see mtl_pipes.m) lists the programs and
 * pipelines a player has needed; it is appended off the render thread at the flip.
 */
#ifndef MTL_PIPES_H
#define MTL_PIPES_H

#import <Metal/Metal.h>
#include <stdint.h>

#include "mtl_shadergen.h"

typedef struct MpProgram MpProgram;

/* Vertex attribute format in a pipeline key: an MTLVertexFormat, or this for an
 * absent attribute (float4, constant step: every vertex reads the same value). */
#define MP_FMT_CONSTANT 0xFF

typedef struct {
    MpProgram *prog;
    uint8_t blend;              /* 0 off; else 1 and the fields below */
    uint8_t src, dst, op;       /* MTLBlendFactor, MTLBlendFactor, MTLBlendOperation */
    uint8_t mask;               /* MTLColorWriteMask */
    uint8_t depth;              /* has a Depth32Float_Stencil8 attachment */
    uint8_t fmt[16];            /* per attribute */
} MpPipeKey;

/* cache_path NULL: no file. */
void mp_init(id<MTLDevice> dev, MTLCompileOptions *opts, int atest_round, const char *cache_path, int trace);
/* Build everything the cache file lists; blocks until done (start of the run). */
void mp_prewarm(void);

/* The program for (vertex program, combiner key); vkey 0 / count 0 = the shared
 * fixed-function shader. NULL while it compiles (or if it failed). */
MpProgram *mp_program(const NvsgCombiner *ck, uint64_t vkey, const uint32_t (*ins)[4], unsigned count);
id<MTLFunction> mp_program_vertex(MpProgram *p);
id<MTLFunction> mp_program_fragment(MpProgram *p);
/* nil while it is being made. */
id<MTLRenderPipelineState> mp_pipeline(const MpPipeKey *k);

/* At the flip: append new cache records (on a worker), print deferred log lines. */
void mp_flip(void);
/* At quit: finish writing the cache file. */
void mp_finish(void);

typedef struct {
    uint32_t programs, pipelines;           /* made in this frame */
    uint32_t waits;                         /* draws skipped while a compile ran, this frame */
    double ms;                              /* render-thread time spent starting them */
} MpFrameStats;
void mp_take_frame_stats(MpFrameStats *out);

#endif
