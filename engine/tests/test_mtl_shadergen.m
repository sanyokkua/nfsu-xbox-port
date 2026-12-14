/*
 * test_mtl_shadergen.m -- the NV2A to MSL translator (mtl_shadergen.c), run on the GPU.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 sanyokkua and contributors
 *
 * Known vertex programs and combiner states go in; the generated MSL is compiled
 * with Metal, its helper functions (nv_vprog, nv_combine, nv_alpha_pass) are called
 * from a small compute kernel, and the results are compared with values worked out
 * by hand from the NV2A semantics. Every source is also built into a render
 * pipeline, so the entry points and the vertex/fragment interface are checked too.
 */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "nv2a_metal/mtl_shadergen.h"

static id<MTLDevice> g_dev;
static id<MTLCommandQueue> g_q;
static int g_fail, g_checks;

#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static int near4(const float *a, float x, float y, float z, float w)
{
    const float e[4] = { x, y, z, w };
    for (int i = 0; i < 4; i++) {
        float tol = 1e-5f * fmaxf(1.0f, fabsf(e[i]));
        if (!(fabsf(a[i] - e[i]) <= tol)) {
            fprintf(stderr, "  got (%g %g %g %g), want (%g %g %g %g)\n", a[0], a[1], a[2], a[3], x, y, z, w);
            return 0;
        }
    }
    return 1;
}

static MTLCompileOptions *options(void)
{
    MTLCompileOptions *o = [MTLCompileOptions new];
    if (@available(macOS 15.0, *))
        o.mathMode = MTLMathModeSafe;
    else
        o.fastMathEnabled = NO;   // NOLINT
    o.languageVersion = MTLLanguageVersion3_0;
    return o;
}

static id<MTLLibrary> compile(const char *src, const char *extra)
{
    NSError *err = nil;
    NSString *s = [NSString stringWithFormat:@"%s\n%s", src, extra ? extra : ""];
    id<MTLLibrary> lib = [g_dev newLibraryWithSource:s options:options() error:&err];
    if (!lib)
        fprintf(stderr, "compile: %s\n----\n%s\n----\n", err.localizedDescription.UTF8String, s.UTF8String);
    return lib;
}

/* Run kernel `name` with buffers 0..n-1 (copied in, copied back). */
static int run(id<MTLLibrary> lib, const char *name, void **bufs, const size_t *sizes, int n)
{
    NSError *err = nil;
    id<MTLFunction> f = [lib newFunctionWithName:@(name)];
    id<MTLComputePipelineState> p = f ? [g_dev newComputePipelineStateWithFunction:f error:&err] : nil;
    id<MTLBuffer> mb[8];
    id<MTLCommandBuffer> cb;
    id<MTLComputeCommandEncoder> e;
    if (!p) {
        fprintf(stderr, "kernel %s: %s\n", name, err ? err.localizedDescription.UTF8String : "missing");
        return 0;
    }
    cb = [g_q commandBuffer];
    e = [cb computeCommandEncoder];
    [e setComputePipelineState:p];
    for (int i = 0; i < n; i++) {
        mb[i] = [g_dev newBufferWithBytes:bufs[i] length:sizes[i] options:MTLResourceStorageModeShared];
        [e setBuffer:mb[i] offset:0 atIndex:i];
    }
    [e dispatchThreads:MTLSizeMake(1, 1, 1) threadsPerThreadgroup:MTLSizeMake(1, 1, 1)];
    [e endEncoding];
    [cb commit];
    [cb waitUntilCompleted];
    for (int i = 0; i < n; i++)
        memcpy(bufs[i], mb[i].contents, sizes[i]);
    return 1;
}

/* ---- vertex program encoder (NV2A instruction layout) ---- */
enum { MUX_ZERO = 0, MUX_R = 1, MUX_V = 2, MUX_C = 3 };
enum { MAC_NOP, MAC_MOV, MAC_MUL, MAC_ADD, MAC_MAD, MAC_DP3, MAC_DPH, MAC_DP4, MAC_DST, MAC_MIN, MAC_MAX,
       MAC_SLT, MAC_SGE, MAC_ARL };
enum { ILU_NOP, ILU_MOV, ILU_RCP, ILU_RCC, ILU_RSQ, ILU_EXP, ILU_LOG, ILU_LIT };
#define XYZW 0x1B
#define WZYX 0xE4
#define XXXX 0x00
#define YYYY 0x55
#define ZZZZ 0xAA
#define WWWW 0xFF

typedef struct { unsigned mux, reg, neg, swz; } Opd;
typedef struct {
    unsigned mac, ilu, in_reg, cidx, rel;
    Opd a, b, c;
    unsigned dst, mac_mask, ilu_mask;
    unsigned out_mask, out_reg, out_addr, out_ilu;
} Ins;

static void enc(uint32_t w[4], Ins i, int final)
{
    w[0] = 0;
    w[1] = (i.ilu << 25) | (i.mac << 21) | (i.cidx << 13) | (i.in_reg << 9) | (i.a.neg << 8) | i.a.swz;
    w[2] = (i.a.reg << 28) | (i.a.mux << 26) | (i.b.neg << 25) | (i.b.swz << 17) | (i.b.reg << 13) |
           (i.b.mux << 11) | (i.c.neg << 10) | (i.c.swz << 2) | (i.c.reg >> 2);
    w[3] = ((i.c.reg & 3) << 30) | (i.c.mux << 28) | (i.mac_mask << 24) | (i.dst << 20) | (i.ilu_mask << 16) |
           (i.out_mask << 12) | (i.out_reg << 11) | (i.out_addr << 3) | (i.out_ilu << 2) | (i.rel << 1) | (final ? 1 : 0);
}

static Opd V(unsigned swz) { Opd o = { MUX_V, 0, 0, swz }; return o; }
static Opd Cn(unsigned swz) { Opd o = { MUX_C, 0, 0, swz }; return o; }
static Opd Rn(unsigned r, unsigned swz) { Opd o = { MUX_R, r, 0, swz }; return o; }

enum { O_POS = 0, O_D0 = 3, O_D1 = 4, O_FOG = 5, O_T0 = 9, O_T1 = 10, O_T2 = 11, O_T3 = 12 };
enum { R_POS, R_D0, R_D1, R_FOG, R_PTS, R_B0, R_B1, R_T0, R_T1, R_T2, R_T3 };

static const char kVpKernel[] =
    "kernel void t_vp(device float4 *vin [[buffer(0)]], constant float4 *c [[buffer(1)]],\n"
    "                 device float4 *out [[buffer(2)]]) {\n"
    "    float4 v[16];\n"
    "    for (int i = 0; i < 16; i++) v[i] = vin[i];\n"
    "    NvVRegs r = nv_vprog(v, c);\n"
    "    out[0] = r.pos; out[1] = r.d0; out[2] = r.d1; out[3] = r.fog; out[4] = r.pts; out[5] = r.b0;\n"
    "    out[6] = r.b1; out[7] = r.t0; out[8] = r.t1; out[9] = r.t2; out[10] = r.t3;\n"
    "}\n";

/* Translate and run `n` instructions; out[11] = the output registers. */
static int vp_run(const uint32_t (*prog)[4], unsigned n, float vin[16][4], float c[192][4], float out[11][4])
{
    NvsgText t = { 0 };
    id<MTLLibrary> lib;
    void *bufs[3] = { vin, c, out };
    size_t sizes[3] = { 16 * 16, 192 * 16, 11 * 16 };
    int ok = nvsg_vertex_msl(&t, prog, n);
    lib = ok ? compile(t.s, kVpKernel) : nil;
    nvsg_text_free(&t);
    return lib && run(lib, "t_vp", bufs, sizes, 3);
}

static float g_v[16][4], g_c[192][4], g_o[11][4];

static void vp_inputs(void)
{
    for (int i = 0; i < 16; i++)
        for (int j = 0; j < 4; j++)
            g_v[i][j] = (float)(i + 1) + 0.25f * (float)j;      /* v[i] = (i+1, i+1.25, i+1.5, i+1.75) */
    for (int i = 0; i < 192; i++)
        for (int j = 0; j < 4; j++)
            g_c[i][j] = (float)i * 0.5f + (float)j;
}

static void test_vertex_programs(void)
{
    uint32_t p[8][4];
    Ins i;

    /* 1. MOV oPos, v0 */
    vp_inputs();
    memset(&i, 0, sizeof i);
    i.mac = MAC_MOV; i.in_reg = 0; i.a = V(XYZW); i.out_mask = 0xF; i.out_reg = 1; i.out_addr = O_POS;
    enc(p[0], i, 1);
    CHECK(vp_run((const uint32_t (*)[4])p, 1, g_v, g_c, g_o));
    CHECK(near4(g_o[R_POS], 1, 1.25f, 1.5f, 1.75f));
    CHECK(near4(g_o[R_D0], 0, 0, 0, 1));       /* untouched outputs keep their start values */
    CHECK(near4(g_o[R_FOG], 0, 0, 0, 0));

    /* 2. DP4 transform: oPos.x = dot(v0, c[96]) ... oPos.w = dot(v0, c[99]) */
    for (int k = 0; k < 4; k++) {
        memset(&i, 0, sizeof i);
        i.mac = MAC_DP4; i.in_reg = 0; i.cidx = 96 + k; i.a = V(XYZW); i.b = Cn(XYZW);
        i.out_mask = 8u >> k; i.out_reg = 1; i.out_addr = O_POS;
        enc(p[k], i, k == 3);
    }
    CHECK(vp_run((const uint32_t (*)[4])p, 4, g_v, g_c, g_o));
    {
        float want[4];
        for (int k = 0; k < 4; k++) {
            float s = 0;
            for (int j = 0; j < 4; j++)
                s += g_v[0][j] * g_c[96 + k][j];
            want[k] = s;
        }
        CHECK(near4(g_o[R_POS], want[0], want[1], want[2], want[3]));
    }

    /* 3. MAD R0 = v1 * c[2] + c[3] (C operand is the constant too), then MOV oD0, R0 with a negated wzyx swizzle */
    memset(&i, 0, sizeof i);
    i.mac = MAC_MAD; i.in_reg = 1; i.cidx = 2; i.a = V(XYZW); i.b = Cn(XYZW); i.c = Cn(XYZW);
    i.dst = 0; i.mac_mask = 0xF;
    enc(p[0], i, 0);
    memset(&i, 0, sizeof i);
    i.mac = MAC_MOV; i.a = Rn(0, WZYX); i.a.neg = 1; i.out_mask = 0xF; i.out_reg = 1; i.out_addr = O_D0;
    enc(p[1], i, 1);
    CHECK(vp_run((const uint32_t (*)[4])p, 2, g_v, g_c, g_o));
    {
        float r[4];
        for (int j = 0; j < 4; j++)
            r[j] = g_v[1][j] * g_c[2][j] + g_c[2][j];
        CHECK(near4(g_o[R_D0], -r[3], -r[2], -r[1], -r[0]));
    }

    /* 4. ILU: RCP of 0 is the interpreter's big value; paired MAC + ILU writes the ILU result to R1 */
    vp_inputs();
    g_v[2][0] = 0.0f;
    g_v[3][0] = 4.0f;
    memset(&i, 0, sizeof i);
    i.ilu = ILU_RCP; i.in_reg = 2; i.c = V(XXXX); i.out_mask = 0x8; i.out_reg = 1; i.out_addr = O_T0;
    i.out_ilu = 1;
    enc(p[0], i, 0);
    memset(&i, 0, sizeof i);   /* MUL R5 = v3 * v3 (xyzw) and RSQ (to R1) of v3.x, MAC result to oT1 */
    i.mac = MAC_MUL; i.ilu = ILU_RSQ; i.in_reg = 3; i.a = V(XYZW); i.b = V(XYZW); i.c = V(XXXX);
    i.dst = 5; i.mac_mask = 0xF; i.ilu_mask = 0xF; i.out_mask = 0xF; i.out_reg = 1; i.out_addr = O_T1;
    enc(p[1], i, 0);
    memset(&i, 0, sizeof i);
    i.mac = MAC_MOV; i.a = Rn(1, XYZW); i.out_mask = 0xF; i.out_reg = 1; i.out_addr = O_T2;
    enc(p[2], i, 0);
    memset(&i, 0, sizeof i);
    i.mac = MAC_ADD; i.a = Rn(5, XYZW); i.c = Rn(1, XYZW); i.out_mask = 0xF; i.out_reg = 1; i.out_addr = O_T3;
    enc(p[3], i, 1);
    CHECK(vp_run((const uint32_t (*)[4])p, 4, g_v, g_c, g_o));
    CHECK(g_o[R_T0][0] == 1.884467e19f);
    CHECK(near4(g_o[R_T0] + 0, g_o[R_T0][0], 0, 0, 1));
    CHECK(near4(g_o[R_T1], 16, 4.25f * 4.25f, 4.5f * 4.5f, 4.75f * 4.75f));
    CHECK(near4(g_o[R_T2], 0.5f, 0.5f, 0.5f, 0.5f));
    CHECK(near4(g_o[R_T3], 16.5f, 4.25f * 4.25f + 0.5f, 4.5f * 4.5f + 0.5f, 4.75f * 4.75f + 0.5f));

    /* 5. ARL + relative constant: a0 = floor(v3.x + 0.001) = 2 (v3.x = 1.9995), oT0 = c[a0 + 5] = c[7];
     *    and a relative index past the end clamps: c[a0 + 190] = c[191] */
    vp_inputs();
    g_v[3][0] = 1.9995f;
    memset(&i, 0, sizeof i);
    i.mac = MAC_ARL; i.in_reg = 3; i.a = V(XXXX);
    enc(p[0], i, 0);
    memset(&i, 0, sizeof i);
    i.mac = MAC_MOV; i.cidx = 5; i.rel = 1; i.a = Cn(XYZW); i.out_mask = 0xF; i.out_reg = 1; i.out_addr = O_T0;
    enc(p[1], i, 0);
    memset(&i, 0, sizeof i);
    i.mac = MAC_MOV; i.cidx = 190; i.rel = 1; i.a = Cn(XYZW); i.out_mask = 0xF; i.out_reg = 1; i.out_addr = O_T1;
    enc(p[2], i, 1);
    CHECK(vp_run((const uint32_t (*)[4])p, 3, g_v, g_c, g_o));
    CHECK(near4(g_o[R_T0], g_c[7][0], g_c[7][1], g_c[7][2], g_c[7][3]));
    CHECK(near4(g_o[R_T1], g_c[191][0], g_c[191][1], g_c[191][2], g_c[191][3]));

    /* 6. A constant write is seen by later reads of the same vertex */
    vp_inputs();
    memset(&i, 0, sizeof i);
    i.mac = MAC_MOV; i.in_reg = 6; i.a = V(XYZW); i.out_mask = 0xF; i.out_reg = 0; i.out_addr = 10;
    enc(p[0], i, 0);
    memset(&i, 0, sizeof i);
    i.mac = MAC_MOV; i.cidx = 10; i.a = Cn(XYZW); i.out_mask = 0x6; i.out_reg = 1; i.out_addr = O_T3;
    enc(p[1], i, 1);
    CHECK(nvsg_vp_writes_constants((const uint32_t (*)[4])p, 2));
    CHECK(vp_run((const uint32_t (*)[4])p, 2, g_v, g_c, g_o));
    CHECK(near4(g_o[R_T3], 0, 7.25f, 7.5f, 1));         /* only y and z written */

    /* 7. LOG, EXP, LIT and the comparisons */
    vp_inputs();
    g_v[4][0] = 10.0f;                 /* log2(10) = 3.3219: e = 3, mantissa 1.25 */
    g_v[5][0] = 2.5f;                  /* exp: (4, 0.5, 2^2.5, 1) */
    g_v[6][0] = 0.5f; g_v[6][1] = 0.25f; g_v[6][3] = 2.0f;     /* lit: (1, 0.5, 0.25^2, 1) */
    memset(&i, 0, sizeof i);
    i.ilu = ILU_LOG; i.in_reg = 4; i.c = V(XXXX); i.out_mask = 0xF; i.out_reg = 1; i.out_addr = O_T0; i.out_ilu = 1;
    enc(p[0], i, 0);
    memset(&i, 0, sizeof i);
    i.ilu = ILU_EXP; i.in_reg = 5; i.c = V(XXXX); i.out_mask = 0xF; i.out_reg = 1; i.out_addr = O_T1; i.out_ilu = 1;
    enc(p[1], i, 0);
    memset(&i, 0, sizeof i);
    i.ilu = ILU_LIT; i.in_reg = 6; i.c = V(XYZW); i.out_mask = 0xF; i.out_reg = 1; i.out_addr = O_T2; i.out_ilu = 1;
    enc(p[2], i, 0);
    memset(&i, 0, sizeof i);           /* SLT v7 < v7.yyyy -> (1, 0, 0, 0) */
    i.mac = MAC_SLT; i.in_reg = 7; i.a = V(XYZW); i.b = V(YYYY); i.out_mask = 0xF; i.out_reg = 1; i.out_addr = O_T3;
    enc(p[3], i, 0);
    memset(&i, 0, sizeof i);           /* DST v7, v8 -> (1, 8.25*9.25, 8.5, 9.75) */
    i.mac = MAC_DST; i.in_reg = 7; i.a = V(XYZW); i.b = V(XYZW); i.b.reg = 0;
    i.out_mask = 0xF; i.out_reg = 1; i.out_addr = O_D1;
    enc(p[4], i, 0);
    memset(&i, 0, sizeof i);           /* DPH v1, c[0] */
    i.mac = MAC_DPH; i.in_reg = 1; i.cidx = 0; i.a = V(XYZW); i.b = Cn(XYZW); i.out_mask = 0xF; i.out_reg = 1;
    i.out_addr = O_FOG;
    enc(p[5], i, 1);
    CHECK(vp_run((const uint32_t (*)[4])p, 6, g_v, g_c, g_o));
    CHECK(near4(g_o[R_T0], 3, 1.25f, log2f(10.0f), 1));
    CHECK(near4(g_o[R_T1], 4, 0.5f, exp2f(2.5f), 1));
    CHECK(near4(g_o[R_T2], 1, 0.5f, 0.0625f, 1));
    CHECK(near4(g_o[R_T3], 1, 0, 0, 0));
    CHECK(near4(g_o[R_D1], 1, 8.25f * 8.25f, 8.5f, 8.75f));
    {
        float d = 2 * 0 + 2.25f * 1 + 2.5f * 2 + 3;         /* c[0] = (0, 1, 2, 3) */
        CHECK(near4(g_o[R_FOG], d, d, d, d));
    }

    /* 8. Length stops at FINAL; the hash depends on the bits */
    {
        uint32_t q[4][4];
        memset(&i, 0, sizeof i);
        i.mac = MAC_MOV; i.a = V(XYZW); i.out_mask = 0xF; i.out_reg = 1;
        enc(q[0], i, 0);
        enc(q[1], i, 1);
        enc(q[2], i, 0);
        CHECK(nvsg_vp_length((const uint32_t (*)[4])q, 0, 3) == 2);
        CHECK(nvsg_vp_length((const uint32_t (*)[4])q, 2, 3) == 1);
        CHECK(nvsg_vp_hash((const uint32_t (*)[4])q, 2) != nvsg_vp_hash((const uint32_t (*)[4])q, 1));
    }
}

/* ---- combiners ---- */
static const char kFcKernel[] =
    "kernel void t_fc(constant NvFUni& u [[buffer(0)]], device float4 *io [[buffer(1)]]) {\n"
    "    io[7] = nv_combine(io[0], io[1], io[2], io[3], io[4], io[5], io[6].x, u);\n"
    "    io[8] = float4(nv_alpha_pass(io[6].y, u) ? 1.0 : 0.0);\n"
    "    io[9] = float4(float(sizeof(NvVUni)), float(sizeof(NvFUni)), 0.0, 0.0);\n"
    "}\n";

static NvsgFragmentUniforms g_u;
static float g_io[10][4];         /* v0 v1 t0 t1 t2 t3 (fog, alpha-test input) | out, alpha pass, sizes */

static void set4(float *d, float a, float b, float c, float e) { d[0] = a; d[1] = b; d[2] = c; d[3] = e; }

static int fc_run(const NvsgCombiner *k)
{
    NvsgText t = { 0 };
    id<MTLLibrary> lib;
    void *bufs[2] = { &g_u, g_io };
    size_t sizes[2] = { sizeof g_u, sizeof g_io };
    int ok = nvsg_fragment_msl(&t, k, 1);
    lib = ok ? compile(t.s, kFcKernel) : nil;
    nvsg_text_free(&t);
    return lib && run(lib, "t_fc", bufs, sizes, 2);
}

static void fc_inputs(void)
{
    memset(&g_u, 0, sizeof g_u);
    memset(g_io, 0, sizeof g_io);
    set4(g_io[0], 0.5f, 1.0f, 0.5f, 0.5f);       /* v0 */
    set4(g_io[1], 0.2f, 0.4f, 0.6f, 0.8f);       /* v1 */
    set4(g_io[2], 0.5f, 0.25f, 1.0f, 0.8f);      /* t0 */
    set4(g_io[3], 0.1f, 0.2f, 0.3f, 0.4f);       /* t1 */
    g_u.atest[0] = 0x207;
}

/* input byte: register, alpha bit, mapping */
#define IN(reg, alpha, map) ((unsigned)(reg) | ((alpha) ? 0x10u : 0u) | ((unsigned)(map) << 5))
#define FIN(reg, alpha, inv) ((unsigned)(reg) | ((alpha) ? 0x10u : 0u) | ((inv) ? 0x20u : 0u))
#define BYTES(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))
enum { RG_ZERO, RG_C0, RG_C1, RG_FOG, RG_V0, RG_V1, RG_T0 = 8, RG_T1, RG_T2, RG_T3, RG_R0, RG_R1, RG_V1R0, RG_EF };

/* final: out = D (rgb) and G (alpha) */
static void final_passes(NvsgCombiner *k, unsigned d_reg, unsigned g_byte)
{
    k->w[NVSG_CK_FINAL0] = BYTES(0, 0, 0, FIN(d_reg, 0, 0));
    k->w[NVSG_CK_FINAL1] = BYTES(0, 0, g_byte, 0);
}

static void test_combiners(void)
{
    NvsgCombiner k;

    /* 1. Modulate: R0 = T0 * V0 (colour and alpha), final passes R0 */
    fc_inputs();
    memset(&k, 0, sizeof k);
    k.w[NVSG_CK_CONTROL] = 1;
    k.w[NVSG_CK_STAGES] = 2;           /* stage 0 PROJECT3D */
    k.w[NVSG_CK_COLOR_ICW] = BYTES(IN(RG_T0, 0, 0), IN(RG_V0, 0, 0), 0, 0);
    k.w[NVSG_CK_COLOR_OCW] = RG_R0 << 4;
    k.w[NVSG_CK_ALPHA_ICW] = BYTES(IN(RG_T0, 1, 0), IN(RG_V0, 1, 0), 0, 0);
    k.w[NVSG_CK_ALPHA_OCW] = RG_R0 << 4;
    final_passes(&k, RG_R0, FIN(RG_R0, 1, 0));
    CHECK(fc_run(&k));
    CHECK(near4(g_io[7], 0.25f, 0.25f, 0.5f, 0.4f));
    CHECK(g_io[9][0] == 128.0f && g_io[9][1] == 480.0f);     /* the C structs match the MSL ones */

    /* 2. Expand-normal dot product into R0 (replicated), clamped to [-1, 1]; final clamps to [0, 1] */
    fc_inputs();
    set4(g_io[2], 1.0f, 0.5f, 0.5f, 1.0f);
    set4(g_u.c0[0], 1.0f, 0.5f, 0.5f, 1.0f);
    memset(&k, 0, sizeof k);
    k.w[NVSG_CK_CONTROL] = 1;
    k.w[NVSG_CK_COLOR_ICW] = BYTES(IN(RG_T0, 0, 2), IN(RG_C0, 0, 2), 0, 0);
    k.w[NVSG_CK_COLOR_OCW] = (RG_R0 << 4) | (1u << 13);
    final_passes(&k, RG_R0, FIN(RG_ZERO, 0, 1));             /* G = 1 - 0 */
    CHECK(fc_run(&k));
    CHECK(near4(g_io[7], 1, 1, 1, 1));

    /* 3. MUX on R0.a (= T0.a at the start): MSB mode vs low-bit mode */
    for (int msb = 0; msb < 2; msb++) {
        fc_inputs();
        g_io[2][3] = 0.2f;             /* round(0.2 * 255) = 51: odd; 0.2 < 0.5 */
        memset(&k, 0, sizeof k);
        k.w[NVSG_CK_CONTROL] = 1 | (msb ? 1u << 8 : 0);
        k.w[NVSG_CK_COLOR_ICW] = BYTES(IN(RG_V0, 0, 0), IN(RG_ZERO, 0, 1), IN(RG_V1, 0, 0), IN(RG_ZERO, 0, 1));
        k.w[NVSG_CK_COLOR_OCW] = (RG_R1 << 8) | (1u << 14);
        final_passes(&k, RG_R1, FIN(RG_ZERO, 0, 0));
        CHECK(fc_run(&k));
        if (msb)
            CHECK(near4(g_io[7], 0.5f, 1.0f, 0.5f, 0));       /* AB = V0 */
        else
            CHECK(near4(g_io[7], 0.2f, 0.4f, 0.6f, 0));       /* CD = V1 */
    }

    /* 4. Scale/bias (x - 0.5) * 2 then the [-1, 1] clamp; the final input clamps negatives to 0 */
    fc_inputs();
    set4(g_io[0], 0.9f, 0.2f, 0.5f, 1.0f);
    memset(&k, 0, sizeof k);
    k.w[NVSG_CK_CONTROL] = 1;
    k.w[NVSG_CK_COLOR_ICW] = BYTES(IN(RG_V0, 0, 0), IN(RG_ZERO, 0, 1), 0, 0);
    k.w[NVSG_CK_COLOR_OCW] = (RG_R0 << 4) | (3u << 15);
    final_passes(&k, RG_R0, FIN(RG_ZERO, 0, 0));
    CHECK(fc_run(&k));
    CHECK(near4(g_io[7], 0.8f, 0, 0, 0));

    /* 5. Blue to alpha: AB's blue lands in R0.a, after the alpha portion wrote 0.9 there */
    fc_inputs();
    memset(&k, 0, sizeof k);
    k.w[NVSG_CK_CONTROL] = 1;
    k.w[NVSG_CK_COLOR_ICW] = BYTES(IN(RG_T1, 0, 0), IN(RG_ZERO, 0, 1), 0, 0);
    k.w[NVSG_CK_COLOR_OCW] = (RG_R0 << 4) | (1u << 19);
    k.w[NVSG_CK_ALPHA_ICW] = BYTES(IN(RG_ZERO, 1, 1), IN(RG_ZERO, 1, 1), 0, 0);
    k.w[NVSG_CK_ALPHA_OCW] = RG_R0 << 4;
    final_passes(&k, RG_R0, FIN(RG_R0, 1, 0));
    CHECK(fc_run(&k));
    CHECK(near4(g_io[7], 0.1f, 0.2f, 0.3f, 0.3f));

    /* 6. Final combiner: A*B + (1-A)*C + D with D = E*F, no general stage */
    fc_inputs();
    memset(&k, 0, sizeof k);
    k.w[NVSG_CK_FINAL0] = BYTES(FIN(RG_V0, 0, 0), FIN(RG_T0, 0, 0), FIN(RG_V1, 0, 0), FIN(RG_EF, 0, 0));
    k.w[NVSG_CK_FINAL1] = BYTES(FIN(RG_T1, 0, 0), FIN(RG_V1, 1, 0), FIN(RG_T0, 1, 1), 0);
    CHECK(fc_run(&k));
    {
        float r = 0.5f * 0.5f + 0.5f * 0.2f + 0.1f * 0.8f;
        float g = 1.0f * 0.25f + 0.0f * 0.4f + 0.2f * 0.8f;
        float b = 0.5f * 1.0f + 0.5f * 0.6f + 0.3f * 0.8f;
        CHECK(near4(g_io[7], r, g, b > 1 ? 1 : b, 1.0f - 0.8f));
    }

    /* 7. V1R0 sum with complemented V1 and the sum clamp; fog register alpha = clamp(fog) */
    fc_inputs();
    g_io[6][0] = 1.7f;
    set4(g_u.fog, 0.3f, 0.2f, 0.1f, 0.0f);
    memset(&k, 0, sizeof k);
    k.w[NVSG_CK_FINAL0] = BYTES(0, 0, 0, FIN(RG_V1R0, 0, 0));
    k.w[NVSG_CK_FINAL1] = BYTES(0, 0, FIN(RG_FOG, 1, 0), (1u << 6) | (1u << 7));
    CHECK(fc_run(&k));
    CHECK(near4(g_io[7], 0.8f, 0.6f, 0.4f, 1.0f));        /* r0.rgb is 0 at the final stage */

    /* 8. UNIQUE_C0: stage 1 reads its own factor, otherwise stage 0's */
    for (int uniq = 0; uniq < 2; uniq++) {
        fc_inputs();
        set4(g_u.c0[0], 0.1f, 0.1f, 0.1f, 0.1f);
        set4(g_u.c0[1], 0.7f, 0.7f, 0.7f, 0.7f);
        memset(&k, 0, sizeof k);
        k.w[NVSG_CK_CONTROL] = 2 | (uniq ? 1u << 12 : 0);
        k.w[NVSG_CK_COLOR_ICW + 1] = BYTES(IN(RG_C0, 0, 0), IN(RG_ZERO, 0, 1), 0, 0);
        k.w[NVSG_CK_COLOR_OCW + 1] = RG_R0 << 4;
        final_passes(&k, RG_R0, FIN(RG_ZERO, 0, 0));
        CHECK(fc_run(&k));
        CHECK(g_io[7][0] == (uniq ? 0.7f : 0.1f));
    }

    /* 9. Alpha test on the rounded 8-bit alpha: GREATER 128 */
    fc_inputs();
    memset(&k, 0, sizeof k);
    g_u.atest[0] = 0x204;
    g_u.atest[1] = 128;
    g_io[6][1] = 0.5f;                 /* round(127.5) = 128: not greater */
    CHECK(fc_run(&k));
    CHECK(g_io[8][0] == 0.0f);
    g_io[6][1] = 0.51f;                /* 130 */
    CHECK(fc_run(&k));
    CHECK(g_io[8][0] == 1.0f);
    g_u.atest[0] = 0x200;              /* NEVER */
    CHECK(fc_run(&k));
    CHECK(g_io[8][0] == 0.0f);
}

/* ---- stage helpers (no GPU) ---- */
static void test_stage_rules(void)
{
    NvsgCombiner k;
    memset(&k, 0, sizeof k);
    k.w[NVSG_CK_STAGES] = 2 | (3u << 5) | (4u << 10) | (15u << 15);
    CHECK(nvsg_stage_texture(&k, 0) == NVSG_TEX_2D);
    CHECK(nvsg_stage_texture(&k, 1) == NVSG_TEX_CUBE);
    CHECK(nvsg_stage_texture(&k, 2) == NVSG_TEX_NONE);
    CHECK(nvsg_stage_texture(&k, 3) == NVSG_TEX_2D);
    /* no combiner reads stage 1 or 2, but stage 3 is dependent (mode 15 > 5): every earlier stage counts as read */
    k.w[NVSG_CK_CONTROL] = 1;
    k.w[NVSG_CK_COLOR_ICW] = BYTES(IN(RG_T0, 0, 0), 0, 0, 0);
    CHECK(nvsg_stage_is_read(&k, 2));
    CHECK(nvsg_stage_is_read(&k, 1));
    k.w[NVSG_CK_STAGES] = 2 | (2u << 5);
    CHECK(nvsg_stage_is_read(&k, 0));
    CHECK(!nvsg_stage_is_read(&k, 1));
    k.w[NVSG_CK_FINAL1] = BYTES(IN(RG_T1, 0, 0), 0, 0, 0);    /* E reads T1 */
    CHECK(nvsg_stage_is_read(&k, 1));
    /* dependent source: stage 2 from bits 19..16, an index >= t means t - 1 */
    k.w[NVSG_CK_STAGE_INPUT] = (3u << 16) | (1u << 20);
    CHECK(nvsg_stage_source(&k, 1) == 0);
    CHECK(nvsg_stage_source(&k, 2) == 1);
    CHECK(nvsg_stage_source(&k, 3) == 1);
    {
        uint32_t regs[0x800];
        memset(regs, 0, sizeof regs);
        regs[0x1E60 / 4] = 0x1234;
        regs[0x0AC0 / 4 + 7] = 0x55;
        regs[0x1E78 / 4] = 0x99;
        nvsg_combiner_from_regs(regs, &k);
        CHECK(k.w[NVSG_CK_CONTROL] == 0x1234 && k.w[NVSG_CK_COLOR_ICW + 7] == 0x55 && k.w[NVSG_CK_STAGE_INPUT] == 0x99);
    }
}

/* ---- every generated source builds a pipeline (entry points and interface agree) ---- */
static void test_pipelines(void)
{
    uint32_t prog[2][4];
    Ins i;
    NvsgCombiner k;
    NvsgText vt = { 0 }, ft = { 0 }, ff = { 0 };
    memset(&i, 0, sizeof i);
    i.mac = MAC_MOV; i.a = V(XYZW); i.out_mask = 0xF; i.out_reg = 1; i.out_addr = O_POS;
    enc(prog[0], i, 1);
    memset(&k, 0, sizeof k);
    k.w[NVSG_CK_STAGES] = 1 | (3u << 5) | (5u << 10) | (16u << 15);   /* 2D, cube, clip plane, dependent GB */
    k.w[NVSG_CK_CONTROL] = 2;
    k.w[NVSG_CK_COLOR_ICW] = BYTES(IN(RG_T0, 0, 0), IN(RG_T1, 0, 0), IN(RG_T3, 0, 0), IN(RG_FOG, 0, 0));
    k.w[NVSG_CK_COLOR_OCW] = RG_R0 << 8;
    final_passes(&k, RG_R0, FIN(RG_R0, 1, 0));
    CHECK(nvsg_vertex_msl(&vt, (const uint32_t (*)[4])prog, 1));
    CHECK(nvsg_vertex_msl(&ff, NULL, 0));
    CHECK(nvsg_fragment_msl(&ft, &k, 0));
    for (int v = 0; v < 2; v++) {
        id<MTLLibrary> vl = compile(v ? ff.s : vt.s, NULL), fl = compile(ft.s, NULL);
        MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
        MTLVertexDescriptor *vd = [MTLVertexDescriptor vertexDescriptor];
        NSError *err = nil;
        CHECK(vl && fl);
        if (!vl || !fl)
            continue;
        for (int a = 0; a < 16; a++) {
            vd.attributes[a].format = MTLVertexFormatFloat4;
            vd.attributes[a].bufferIndex = a;
            vd.layouts[a].stride = 16;
        }
        d.vertexFunction = [vl newFunctionWithName:@"nv_vs"];
        d.fragmentFunction = [fl newFunctionWithName:@"nv_fs"];
        d.vertexDescriptor = vd;
        d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
        CHECK([g_dev newRenderPipelineStateWithDescriptor:d error:&err] != nil);
        if (err)
            fprintf(stderr, "pipeline: %s\n", err.localizedDescription.UTF8String);
    }
    nvsg_text_free(&vt);
    nvsg_text_free(&ft);
    nvsg_text_free(&ff);
}

int main(void)
{
    @autoreleasepool {
        g_dev = MTLCreateSystemDefaultDevice();
        if (!g_dev) {
            printf("no Metal device: skipped\n");
            return 0;
        }
        g_q = [g_dev newCommandQueue];
        test_stage_rules();
        test_vertex_programs();
        test_combiners();
        test_pipelines();
    }
    printf("mtl_shadergen: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
