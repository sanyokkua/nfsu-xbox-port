/*
 * mtl_shadergen.c -- NV2A vertex programs and register combiners to MSL (see mtl_shadergen.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 sanyokkua and contributors
 *
 * Written from the NV2A register and instruction layouts (public NV097 "Kelvin"
 * method names) and a behaviour description of the combiners and the vertex
 * program instructions (docs/PORTING.md, "Own Metal renderer"). The vertex
 * program translation mirrors the executor's CPU interpreter instruction for
 * instruction, including its special values (1.884467e19 for 1/0 and friends).
 */
#include "mtl_shadergen.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(NvsgVertexUniforms) == 128, "vertex uniforms: keep in step with the prelude");
_Static_assert(sizeof(NvsgFragmentUniforms) == 480, "fragment uniforms: keep in step with the prelude");

/* ======================================================================
 * Text
 * ====================================================================== */

void nvsg_text_free(NvsgText *t)
{
    free(t->s);
    memset(t, 0, sizeof *t);
}

static void put(NvsgText *t, const char *fmt, ...)
{
    va_list ap;
    int n;
    if (t->failed)
        return;
    for (;;) {
        size_t room = t->cap - t->len;
        va_start(ap, fmt);
        n = vsnprintf(t->s ? t->s + t->len : NULL, t->s ? room : 0, fmt, ap);
        va_end(ap);
        if (n < 0) {
            t->failed = 1;
            return;
        }
        if (t->s && (size_t)n < room) {
            t->len += (size_t)n;
            return;
        }
        {
            size_t cap = t->cap ? t->cap * 2 : 16384;
            char *s;
            while (cap - t->len <= (size_t)n)
                cap *= 2;
            s = realloc(t->s, cap);
            if (!s) {
                t->failed = 1;
                return;
            }
            t->s = s;
            t->cap = cap;
        }
    }
}

/* ======================================================================
 * Prelude: uniform blocks, vertex output, the shared vertex tail
 * ====================================================================== */

static const char kPrelude[] =
    "#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "#ifndef NV_INVARIANT\n#define NV_INVARIANT\n#endif\n"
    "struct NvVUni {\n"
    "    float4 surf;      // 2/W, 2/H, 1/zmax, snap offset x\n"
    "    float4 m[4];      // composite rows\n"
    "    float4 vpoff;     // viewport offset\n"
    "    float4 aa;        // AA x, AA y, path (1 fixed function), snap offset y\n"
    "    float4 opt;       // per-vertex depth clamp\n"
    "};\n"
    "struct NvFUni {\n"
    "    float4 tscale[4];\n"
    "    float4 c0[8];\n"
    "    float4 c1[8];\n"
    "    float4 fin0, fin1, fogc;\n"
    "    float4 border[4];\n"
    "    uint4 bmask;\n"
    "    float4 atest;     // function, reference\n"
    "    float4 zcull;     // on, min, max\n"
    "};\n"
    "struct NvVIn {\n"
    "    float4 v0 [[attribute(0)]];   float4 v1 [[attribute(1)]];\n"
    "    float4 v2 [[attribute(2)]];   float4 v3 [[attribute(3)]];\n"
    "    float4 v4 [[attribute(4)]];   float4 v5 [[attribute(5)]];\n"
    "    float4 v6 [[attribute(6)]];   float4 v7 [[attribute(7)]];\n"
    "    float4 v8 [[attribute(8)]];   float4 v9 [[attribute(9)]];\n"
    "    float4 v10 [[attribute(10)]]; float4 v11 [[attribute(11)]];\n"
    "    float4 v12 [[attribute(12)]]; float4 v13 [[attribute(13)]];\n"
    "    float4 v14 [[attribute(14)]]; float4 v15 [[attribute(15)]];\n"
    "};\n"
    "struct NvVOut {\n"
    "    float4 pos [[position]] NV_INVARIANT;\n"
    "    float4 d0;\n"
    "    float4 d1;\n"
    "    float4 t0;\n"
    "    float4 t1;\n"
    "    float4 t2;\n"
    "    float4 t3;\n"
    "    float fog;\n"
    "    float2 zw;        // (z / zmax) * w and w, for the clip-range cull\n"
    "    float psize [[point_size]];\n"
    "};\n"
    /* NV2A sub-pixel snap (1/16 pixel), with vertices on a whole or half title
     * pixel moved by up to half a stored pixel so full-screen passes and 2D land
     * on stored pixel centres at any render scale. */
    "static float nv_snap(float v, float w, float o) {\n"
    "    if (w <= 0.0) return v;\n"
    "    float h = 0.5 - o;\n"
    "    float r = (v / w) * 16.0;\n"
    "    float p = trunc(r) / 16.0;\n"
    "    float f = p - floor(p);\n"
    "    float cs = f - (f > 0.5 ? 1.0 : 0.0);\n"
    "    float d = min(max(0.0, cs - h), cs + h - 1.0 / 64.0);\n"
    "    bool edge = abs(2.0 * r - round(2.0 * r)) <= 0.004 && abs(2.0 * f - round(2.0 * f)) <= 0.002;\n"
    "    return (p - (edge ? d : 0.0)) * w;\n"
    "}\n"
    /* screen position x w (X, Y, Z) and w -> Metal clip space; rows top-first */
    "static void nv_place(thread NvVOut& o, float3 S, float w, constant NvVUni& u) {\n"
    "    float x = nv_snap(S.x, w, u.surf.w);\n"
    "    float y = nv_snap(S.y, w, u.aa.w);\n"
    "    float z = S.z * u.surf.z;\n"
    "    o.pos = float4(x * u.surf.x - w, w - y * u.surf.y,\n"
    "                   (u.opt.x > 0.5 && w > 0.0) ? clamp(z, 0.0, w) : z, w);\n"
    "    o.zw = float2(z, w);\n"
    "    o.psize = 1.0;\n"
    "}\n";

/* ======================================================================
 * Combiner key and stage helpers
 * ====================================================================== */

void nvsg_combiner_from_regs(const uint32_t *regs, NvsgCombiner *out)
{
    int i;
    for (i = 0; i < 8; i++) {
        out->w[NVSG_CK_COLOR_ICW + i] = regs[0x0AC0 / 4 + i];
        out->w[NVSG_CK_COLOR_OCW + i] = regs[0x1E40 / 4 + i];
        out->w[NVSG_CK_ALPHA_ICW + i] = regs[0x0260 / 4 + i];
        out->w[NVSG_CK_ALPHA_OCW + i] = regs[0x0AA0 / 4 + i];
    }
    out->w[NVSG_CK_CONTROL] = regs[0x1E60 / 4];
    out->w[NVSG_CK_FINAL0] = regs[0x0288 / 4];
    out->w[NVSG_CK_FINAL1] = regs[0x028C / 4];
    out->w[NVSG_CK_STAGES] = regs[0x1E70 / 4];
    out->w[NVSG_CK_STAGE_INPUT] = regs[0x1E78 / 4];
}

unsigned nvsg_stage_mode(const NvsgCombiner *k, int t)
{
    return (k->w[NVSG_CK_STAGES] >> (5 * t)) & 0x1F;
}

int nvsg_stage_texture(const NvsgCombiner *k, int t)
{
    unsigned m = nvsg_stage_mode(k, t);
    switch (m) {
    case 0: case 4: case 5:
        return NVSG_TEX_NONE;
    case 3:
        return NVSG_TEX_CUBE;
    case 15: case 16:
        return t == 0 ? NVSG_TEX_NONE : NVSG_TEX_2D;
    default:
        return m <= 18 ? NVSG_TEX_2D : NVSG_TEX_NONE;
    }
}

int nvsg_stage_source(const NvsgCombiner *k, int t)
{
    int s;
    if (t <= 1)
        return 0;
    s = (int)((k->w[NVSG_CK_STAGE_INPUT] >> (t == 2 ? 16 : 20)) & 0xF);
    return s >= t ? t - 1 : s;
}

static int general_stage_count(const NvsgCombiner *k)
{
    unsigned n = k->w[NVSG_CK_CONTROL] & 0xFF;
    return n > 8 ? 8 : (int)n;
}

int nvsg_stage_is_read(const NvsgCombiner *k, int t)
{
    unsigned reg = 8u + (unsigned)t;
    unsigned n = k->w[NVSG_CK_CONTROL] & 0xF;
    unsigned i, b;
    if (n > 8)
        n = 8;
    for (i = 0; i < n; i++)
        for (b = 0; b < 4; b++)
            if (((k->w[NVSG_CK_COLOR_ICW + i] >> (8 * b)) & 0xF) == reg ||
                ((k->w[NVSG_CK_ALPHA_ICW + i] >> (8 * b)) & 0xF) == reg)
                return 1;
    for (b = 0; b < 4; b++)
        if (((k->w[NVSG_CK_FINAL0] >> (8 * b)) & 0xF) == reg)
            return 1;
    for (b = 1; b < 4; b++)                  /* G, F, E */
        if (((k->w[NVSG_CK_FINAL1] >> (8 * b)) & 0xF) == reg)
            return 1;
    for (i = (unsigned)t + 1; i < 4; i++)
        if (nvsg_stage_mode(k, (int)i) > 5)
            return 1;
    return 0;
}

/* ======================================================================
 * Vertex programs
 * ====================================================================== */

/* Field extraction, NV2A instruction layout (w0..w3 = the slot's dwords). */
#define F(word, hi, lo) (((word) >> (lo)) & ((1u << ((hi) - (lo) + 1)) - 1))

unsigned nvsg_vp_length(const uint32_t (*slots)[4], unsigned start, unsigned nslots)
{
    unsigned i;
    for (i = start; i < nslots; i++)
        if (slots[i][3] & 1)
            return i - start + 1;
    return start < nslots ? nslots - start : 0;
}

uint64_t nvsg_vp_hash(const uint32_t (*ins)[4], unsigned count)
{
    uint64_t h = 0xcbf29ce484222325ull;
    unsigned i, j, b;
    for (i = 0; i < count; i++)
        for (j = 0; j < 4; j++)
            for (b = 0; b < 4; b++) {
                h ^= (ins[i][j] >> (8 * b)) & 0xFF;
                h *= 0x100000001b3ull;
            }
    return h ? h : 1;
}

int nvsg_vp_writes_constants(const uint32_t (*ins)[4], unsigned count)
{
    unsigned i;
    for (i = 0; i < count; i++)
        if (F(ins[i][3], 15, 12) && !F(ins[i][3], 11, 11))
            return 1;
    return 0;
}

static const char kComp[4] = { 'x', 'y', 'z', 'w' };

/* "R3", "v[2]", "c[clamp(a0 + 5, 0, 191)]" ... for an operand, with its swizzle and sign. */
static void operand(NvsgText *t, unsigned mux, unsigned reg, unsigned neg, unsigned swz,
                    unsigned in_reg, unsigned cidx, int rel, const char *cname)
{
    char sw[6];
    int i;
    for (i = 0; i < 4; i++)
        sw[i] = kComp[(swz >> (6 - 2 * i)) & 3];
    sw[4] = 0;
    put(t, neg ? "(-" : "(");
    switch (mux) {
    case 1:                                     /* temporary */
        if (reg < 12)
            put(t, "R%u", reg);
        else if (reg == 12)
            put(t, "o.pos");
        else
            put(t, "float4(0.0)");
        break;
    case 2:
        put(t, "v[%u]", in_reg);
        break;
    case 3:
        if (rel)
            put(t, "%s[clamp(a0 + %u, 0, 191)]", cname, cidx);
        else
            put(t, "%s[%u]", cname, cidx > 191 ? 191 : cidx);
        break;
    default:
        put(t, "float4(0.0)");
        break;
    }
    if (strcmp(sw, "xyzw") != 0)
        put(t, ".%s", sw);
    put(t, ")");
}

static void mask_text(char *out, unsigned mask4)   /* bit 3 = x .. bit 0 = w */
{
    int n = 0, i;
    for (i = 0; i < 4; i++)
        if (mask4 & (8u >> i))
            out[n++] = kComp[i];
    out[n] = 0;
}

static const char *out_reg_name(unsigned addr)
{
    static const char *const names[13] = {
        "o.pos", NULL, NULL, "o.d0", "o.d1", "o.fog", "o.pts", "o.b0", "o.b1", "o.t0", "o.t1", "o.t2", "o.t3"
    };
    return addr < 13 ? names[addr] : NULL;
}

static void temp_write(NvsgText *t, unsigned dst, unsigned mask, const char *val)
{
    char m[5];
    if (!mask || dst >= 13)
        return;
    mask_text(m, mask);
    if (dst == 12)
        put(t, "    o.pos.%s = %s.%s;\n", m, val, m);
    else
        put(t, "    R%u.%s = %s.%s;\n", dst, m, val, m);
}

static void emit_vprog(NvsgText *t, const uint32_t (*ins)[4], unsigned count)
{
    int cw = nvsg_vp_writes_constants(ins, count);
    const char *cn = cw ? "cw" : "c";
    unsigned i;

    put(t, "struct NvVRegs { float4 pos, d0, d1, fog, pts, b0, b1, t0, t1, t2, t3; };\n");
    put(t, "static NvVRegs nv_vprog(thread const float4 *v, constant float4 *c) {\n");
    put(t, "    NvVRegs o;\n");
    put(t, "    o.pos = o.fog = o.pts = float4(0.0);\n");
    put(t, "    o.d0 = o.d1 = o.b0 = o.b1 = o.t0 = o.t1 = o.t2 = o.t3 = float4(0.0, 0.0, 0.0, 1.0);\n");
    put(t, "    float4 R0 = 0.0, R1 = 0.0, R2 = 0.0, R3 = 0.0, R4 = 0.0, R5 = 0.0;\n");
    put(t, "    float4 R6 = 0.0, R7 = 0.0, R8 = 0.0, R9 = 0.0, R10 = 0.0, R11 = 0.0;\n");
    put(t, "    int a0 = 0;\n");
    put(t, "    float4 A, B, C, m, l;\n");
    put(t, "    (void)a0; (void)A; (void)B; (void)C; (void)m; (void)l;\n");
    if (cw)
        put(t, "    float4 cw[192];\n    for (int i = 0; i < 192; i++) cw[i] = c[i];\n");

    for (i = 0; i < count; i++) {
        uint32_t w1 = ins[i][1], w2 = ins[i][2], w3 = ins[i][3];
        unsigned mac = F(w1, 24, 21), ilu = F(w1, 27, 25);
        unsigned in_reg = F(w1, 12, 9), cidx = F(w1, 20, 13);
        int rel = (int)F(w3, 1, 1);
        unsigned dst = F(w3, 23, 20), mac_mask = F(w3, 27, 24), ilu_mask = F(w3, 19, 16);
        unsigned out_mask = F(w3, 15, 12), out_ilu = F(w3, 2, 2), out_addr = F(w3, 10, 3);
        unsigned out_is_reg = F(w3, 11, 11);
        unsigned c_reg = (F(w2, 1, 0) << 2) | F(w3, 31, 30);

        put(t, "    // %u: %08X %08X %08X %08X\n", i, ins[i][0], w1, w2, w3);
        put(t, "    A = ");
        operand(t, F(w2, 27, 26), F(w2, 31, 28), F(w1, 8, 8), F(w1, 7, 0), in_reg, cidx, rel, cn);
        put(t, ";\n    B = ");
        operand(t, F(w2, 12, 11), F(w2, 16, 13), F(w2, 25, 25), F(w2, 24, 17), in_reg, cidx, rel, cn);
        put(t, ";\n    C = ");
        operand(t, F(w3, 29, 28), c_reg, F(w2, 10, 10), F(w2, 9, 2), in_reg, cidx, rel, cn);
        put(t, ";\n");

        switch (mac) {
        case 1: put(t, "    m = A;\n"); break;
        case 2: put(t, "    m = A * B;\n"); break;
        case 3: put(t, "    m = A + C;\n"); break;
        case 4: put(t, "    m = A * B + C;\n"); break;
        case 5: put(t, "    m = float4(dot(A.xyz, B.xyz));\n"); break;
        case 6: put(t, "    m = float4(dot(A.xyz, B.xyz) + B.w);\n"); break;
        case 7: put(t, "    m = float4(dot(A, B));\n"); break;
        case 8: put(t, "    m = float4(1.0, A.y * B.y, A.z, B.w);\n"); break;
        case 9: put(t, "    m = min(A, B);\n"); break;
        case 10: put(t, "    m = max(A, B);\n"); break;
        case 11: put(t, "    m = select(float4(0.0), float4(1.0), A < B);\n"); break;
        case 12: put(t, "    m = select(float4(0.0), float4(1.0), A >= B);\n"); break;
        case 13: put(t, "    m = A;\n"); break;
        default: break;
        }
        switch (ilu) {
        case 1: put(t, "    l = C;\n"); break;
        case 2: put(t, "    l = float4(nv_rcp(C.x));\n"); break;
        case 3: put(t, "    l = float4(nv_rcc(C.x));\n"); break;
        case 4: put(t, "    l = float4(nv_rcp(sqrt(abs(C.x))));\n"); break;
        case 5: put(t, "    l = nv_exp(C.x);\n"); break;
        case 6: put(t, "    l = nv_log(C.x);\n"); break;
        case 7: put(t, "    l = nv_lit(C);\n"); break;
        default: break;
        }
        if (mac == 13)
            put(t, "    a0 = int(floor(A.x + 0.001));\n");
        else if (mac)
            temp_write(t, dst, mac_mask, "m");
        if (ilu)
            temp_write(t, mac ? 1u : dst, ilu_mask, "l");
        if (out_mask && (out_ilu ? ilu : mac)) {
            char m[5];
            const char *val = out_ilu ? "l" : "m";
            mask_text(m, out_mask);
            if (out_is_reg) {
                const char *name = out_reg_name(out_addr);
                if (name)
                    put(t, "    %s.%s = %s.%s;\n", name, m, val, m);
            } else if (rel) {
                put(t, "    %s[clamp(a0 + %u, 0, 191)].%s = %s.%s;\n", cn, out_addr, m, val, m);
            } else {
                put(t, "    %s[%u].%s = %s.%s;\n", cn, out_addr > 191 ? 191 : out_addr, m, val, m);
            }
        }
    }
    put(t, "    return o;\n}\n");
}

static const char kVertexHelpers[] =
    "static float nv_rcp(float x) { return x != 0.0 ? 1.0 / x : 1.884467e19; }\n"
    "static float nv_rcc(float x) {\n"
    "    float r = nv_rcp(x);\n"
    "    float a = clamp(abs(r), 5.42101e-20, 1.884467e19);\n"
    "    return r < 0.0 ? -a : a;\n"
    "}\n"
    "static float4 nv_exp(float x) {\n"
    "    float f = floor(x);\n"
    "    return float4(exp2(f), x - f, exp2(x), 1.0);\n"
    "}\n"
    "static float4 nv_log(float x) {\n"
    "    if (x == 0.0) return float4(-1.884467e19, 1.0, -1.884467e19, 1.0);\n"
    "    float a = abs(x), l = log2(a), e = floor(l);\n"
    "    return float4(e, a / exp2(e), l, 1.0);\n"
    "}\n"
    "static float4 nv_lit(float4 c) {\n"
    "    float lx = max(c.x, 0.0), ly = max(c.y, 0.0), p = clamp(c.w, -127.996, 127.996);\n"
    "    return float4(1.0, lx, (lx > 0.0 && ly > 0.0) ? exp2(p * log2(ly)) : 0.0, 1.0);\n"
    "}\n";

int nvsg_vertex_msl(NvsgText *out, const uint32_t (*ins)[4], unsigned count)
{
    put(out, "%s", kPrelude);
    if (!count) {
        /* fixed function (u.aa.z = 1) or pre-transformed (0); attribute slots:
         * 0 position, 3 diffuse, 4 specular, 9-12 texture coordinates */
        put(out,
            "vertex NvVOut nv_vs(NvVIn in [[stage_in]], constant NvVUni& u [[buffer(16)]]) {\n"
            "    NvVOut o;\n"
            "    float4 p = in.v0;\n"
            "    float3 S;\n"
            "    float w;\n"
            "    if (u.aa.z > 0.5) {\n"
            "        float4 clip = float4(dot(u.m[0], p), dot(u.m[1], p), dot(u.m[2], p), dot(u.m[3], p));\n"
            "        w = abs(clip.w) < 1e-6 ? 1e-6 : clip.w;\n"
            "        S = clip.xyz + u.vpoff.xyz * w;\n"
            "        S.xy *= u.aa.xy;\n"
            "    } else {\n"
            "        w = p.w > 0.0 ? 1.0 / p.w : 1.0;\n"
            "        S = p.xyz * w;\n"
            "    }\n"
            "    nv_place(o, S, w, u);\n"
            "    o.d0 = saturate(in.v3);\n"
            "    o.d1 = saturate(in.v4);\n"
            "    o.t0 = in.v9;\n"
            "    o.t1 = in.v10;\n"
            "    o.t2 = in.v11;\n"
            "    o.t3 = in.v12;\n"
            "    o.fog = 0.0;\n"
            "    return o;\n"
            "}\n");
        return !out->failed;
    }
    put(out, "%s", kVertexHelpers);
    emit_vprog(out, ins, count);
    put(out,
        "vertex NvVOut nv_vs(NvVIn in [[stage_in]], constant NvVUni& u [[buffer(16)]],\n"
        "                    constant float4 *cb [[buffer(17)]], uint iid [[instance_id]]) {\n"
        "    float4 v[16] = { in.v0, in.v1, in.v2, in.v3, in.v4, in.v5, in.v6, in.v7,\n"
        "                     in.v8, in.v9, in.v10, in.v11, in.v12, in.v13, in.v14, in.v15 };\n"
        "    NvVRegs r = nv_vprog(v, cb + iid * 192);\n"
        "    NvVOut o;\n"
        "    float w = abs(r.pos.w) < 1e-6 ? 1e-6 : r.pos.w;\n"
        "    nv_place(o, float3(r.pos.x * u.aa.x, r.pos.y * u.aa.y, r.pos.z) * w, w, u);\n"
        "    o.d0 = saturate(r.d0);\n"
        "    o.d1 = saturate(r.d1);\n"
        "    o.t0 = r.t0;\n"
        "    o.t1 = r.t1;\n"
        "    o.t2 = r.t2;\n"
        "    o.t3 = r.t3;\n"
        "    o.fog = r.fog.x;\n"
        "    return o;\n"
        "}\n");
    return !out->failed;
}

/* ======================================================================
 * Register combiners
 * ====================================================================== */

/* A general-stage input: register value (the stage's C0/C1 choice applied). */
static void general_reg(char *buf, size_t n, unsigned reg, int stage, uint32_t control)
{
    int c0 = (control & (1u << 12)) ? stage : 0;
    int c1 = (control & (1u << 16)) ? stage : 0;
    switch (reg) {
    case 1: snprintf(buf, n, "u.c0[%d]", c0); break;
    case 2: snprintf(buf, n, "u.c1[%d]", c1); break;
    case 3: snprintf(buf, n, "fg"); break;
    case 4: snprintf(buf, n, "v0"); break;
    case 5: snprintf(buf, n, "v1"); break;
    case 8: case 9: case 10: case 11: snprintf(buf, n, "t%u", reg - 8); break;
    case 12: snprintf(buf, n, "r0"); break;
    case 13: snprintf(buf, n, "r1"); break;
    default: snprintf(buf, n, "float4(0.0)"); break;
    }
}

/* Input mapping of x (text) into out. */
static void mapped(NvsgText *t, unsigned map, const char *x)
{
    switch (map) {
    case 0: put(t, "max(%s, 0.0)", x); break;
    case 1: put(t, "(1.0 - saturate(%s))", x); break;
    case 2: put(t, "(2.0 * max(%s, 0.0) - 1.0)", x); break;
    case 3: put(t, "(1.0 - 2.0 * max(%s, 0.0))", x); break;
    case 4: put(t, "(max(%s, 0.0) - 0.5)", x); break;
    case 5: put(t, "(0.5 - max(%s, 0.0))", x); break;
    case 6: put(t, "(%s)", x); break;
    default: put(t, "(-(%s))", x); break;
    }
}

/* One input byte: register 3..0, ALPHA bit 4, mapping 7..5. rgb: the colour portion. */
static void general_input(NvsgText *t, unsigned byte, int stage, uint32_t control, int rgb)
{
    char reg[32], sel[48];
    general_reg(reg, sizeof reg, byte & 0xF, stage, control);
    if (rgb)
        snprintf(sel, sizeof sel, (byte & 0x10) ? "%s.aaa" : "%s.rgb", reg);
    else
        snprintf(sel, sizeof sel, (byte & 0x10) ? "%s.a" : "%s.b", reg);
    mapped(t, (byte >> 5) & 7, sel);
}

/* Scale/bias (OCW bits 17..15) then clamp to [-1, 1]. */
static void scaled(NvsgText *t, unsigned op, const char *x)
{
    switch (op) {
    case 1: put(t, "clamp(%s - 0.5, -1.0, 1.0)", x); break;
    case 2: put(t, "clamp(%s * 2.0, -1.0, 1.0)", x); break;
    case 3: put(t, "clamp((%s - 0.5) * 2.0, -1.0, 1.0)", x); break;
    case 4: put(t, "clamp(%s * 4.0, -1.0, 1.0)", x); break;
    case 6: put(t, "clamp(%s * 0.5, -1.0, 1.0)", x); break;
    default: put(t, "clamp(%s, -1.0, 1.0)", x); break;
    }
}

static const char *dest_name(unsigned d)
{
    switch (d) {
    case 4: return "v0";
    case 5: return "v1";
    case 8: return "t0";
    case 9: return "t1";
    case 10: return "t2";
    case 11: return "t3";
    case 12: return "r0";
    case 13: return "r1";
    default: return NULL;
    }
}

static void emit_general_stage(NvsgText *t, const NvsgCombiner *k, int i)
{
    uint32_t control = k->w[NVSG_CK_CONTROL];
    uint32_t cicw = k->w[NVSG_CK_COLOR_ICW + i], cocw = k->w[NVSG_CK_COLOR_OCW + i];
    uint32_t aicw = k->w[NVSG_CK_ALPHA_ICW + i], aocw = k->w[NVSG_CK_ALPHA_OCW + i];
    static const char *const names[4] = { "A", "B", "C", "D" };
    const char *sel = (control & (1u << 8)) ? "r0.a >= 0.5" : "(int(round(r0.a * 255.0)) & 1) != 0";
    const char *d;
    int j;

    put(t, "    {   // general stage %d: colour %08X %08X, alpha %08X %08X\n", i, cicw, cocw, aicw, aocw);
    for (j = 0; j < 4; j++) {
        put(t, "        float3 c%s = ", names[j]);
        general_input(t, (cicw >> (24 - 8 * j)) & 0xFF, i, control, 1);
        put(t, ";\n");
    }
    for (j = 0; j < 4; j++) {
        put(t, "        float a%s = ", names[j]);
        general_input(t, (aicw >> (24 - 8 * j)) & 0xFF, i, control, 0);
        put(t, ";\n");
    }
    put(t, (cocw & (1u << 13)) ? "        float3 cab = float3(dot(cA, cB));\n" : "        float3 cab = cA * cB;\n");
    put(t, (cocw & (1u << 12)) ? "        float3 ccd = float3(dot(cC, cD));\n" : "        float3 ccd = cC * cD;\n");
    if (cocw & (1u << 14))
        put(t, "        float3 csum = (%s) ? ccd : cab;\n", sel);
    else
        put(t, "        float3 csum = cab + ccd;\n");
    put(t, "        float aab = aA * aB, acd = aC * aD;\n");
    if (aocw & (1u << 14))
        put(t, "        float asum = (%s) ? acd : aab;\n", sel);
    else
        put(t, "        float asum = aab + acd;\n");
    put(t, "        cab = ");
    scaled(t, (cocw >> 15) & 7, "cab");
    put(t, ";\n        ccd = ");
    scaled(t, (cocw >> 15) & 7, "ccd");
    put(t, ";\n        csum = ");
    scaled(t, (cocw >> 15) & 7, "csum");
    put(t, ";\n        aab = ");
    scaled(t, (aocw >> 15) & 7, "aab");
    put(t, ";\n        acd = ");
    scaled(t, (aocw >> 15) & 7, "acd");
    put(t, ";\n        asum = ");
    scaled(t, (aocw >> 15) & 7, "asum");
    put(t, ";\n");
    /* writes: colour AB, CD, SUM; alpha AB, CD, SUM; blue to alpha */
    if ((d = dest_name((cocw >> 4) & 0xF)))
        put(t, "        %s.rgb = cab;\n", d);
    if ((d = dest_name(cocw & 0xF)))
        put(t, "        %s.rgb = ccd;\n", d);
    if ((d = dest_name((cocw >> 8) & 0xF)))
        put(t, "        %s.rgb = csum;\n", d);
    if ((d = dest_name((aocw >> 4) & 0xF)))
        put(t, "        %s.a = aab;\n", d);
    if ((d = dest_name(aocw & 0xF)))
        put(t, "        %s.a = acd;\n", d);
    if ((d = dest_name((aocw >> 8) & 0xF)))
        put(t, "        %s.a = asum;\n", d);
    if ((cocw & (1u << 19)) && (d = dest_name((cocw >> 4) & 0xF)))
        put(t, "        %s.a = cab.b;\n", d);
    if ((cocw & (1u << 18)) && (d = dest_name(cocw & 0xF)))
        put(t, "        %s.a = ccd.b;\n", d);
    put(t, "    }\n");
}

/* A final-combiner input: register 3..0, ALPHA bit 4, INVERT bit 5. */
static void final_input(NvsgText *t, unsigned byte, int rgb)
{
    const char *reg;
    char sel[48];
    switch (byte & 0xF) {
    case 1: reg = "u.fin0"; break;
    case 2: reg = "u.fin1"; break;
    case 3: reg = "fg"; break;
    case 4: reg = "v0"; break;
    case 5: reg = "v1"; break;
    case 8: reg = "t0"; break;
    case 9: reg = "t1"; break;
    case 10: reg = "t2"; break;
    case 11: reg = "t3"; break;
    case 12: reg = "r0"; break;
    case 13: reg = "r1"; break;
    case 14: reg = "fv1r0"; break;
    case 15: reg = "fef"; break;
    default: reg = "float4(0.0)"; break;
    }
    if (rgb)
        snprintf(sel, sizeof sel, (byte & 0x10) ? "%s.aaa" : "%s.rgb", reg);
    else
        snprintf(sel, sizeof sel, (byte & 0x10) ? "%s.a" : "%s.b", reg);
    if (byte & 0x20)
        put(t, "(1.0 - saturate(%s))", sel);
    else
        put(t, "saturate(%s)", sel);
}

static void emit_combine(NvsgText *t, const NvsgCombiner *k)
{
    uint32_t cw0 = k->w[NVSG_CK_FINAL0], cw1 = k->w[NVSG_CK_FINAL1];
    int n = general_stage_count(k), i;

    put(t, "static float4 nv_combine(float4 v0, float4 v1, float4 t0, float4 t1, float4 t2, float4 t3,\n"
           "                         float fog, constant NvFUni& u) {\n");
    put(t, "    float4 r0 = float4(0.0, 0.0, 0.0, t0.a), r1 = float4(0.0);\n");
    put(t, "    float4 fg = float4(u.fogc.rgb, saturate(fog));\n");
    put(t, "    (void)r1; (void)fg;\n");
    for (i = 0; i < n; i++)
        emit_general_stage(t, k, i);
    put(t, "    // final combiner %08X %08X\n", cw0, cw1);
    put(t, "    float4 fv1r0 = float4(%s + %s, 0.0);\n",
        (cw1 & (1u << 6)) ? "(1.0 - saturate(v1.rgb))" : "saturate(v1.rgb)",
        (cw1 & (1u << 5)) ? "(1.0 - saturate(r0.rgb))" : "saturate(r0.rgb)");
    if (cw1 & (1u << 7))
        put(t, "    fv1r0 = saturate(fv1r0);\n");
    put(t, "    float4 fef = float4(0.0);\n");
    {
        /* E or F naming EF_PROD itself reads zero */
        unsigned e = (cw1 >> 24) & 0xFF, f = (cw1 >> 16) & 0xFF;
        put(t, "    fef = float4(");
        final_input(t, e, 1);
        put(t, " * ");
        final_input(t, f, 1);
        put(t, ", 0.0);\n");
    }
    put(t, "    float3 fA = ");
    final_input(t, (cw0 >> 24) & 0xFF, 1);
    put(t, ";\n    float3 fB = ");
    final_input(t, (cw0 >> 16) & 0xFF, 1);
    put(t, ";\n    float3 fC = ");
    final_input(t, (cw0 >> 8) & 0xFF, 1);
    put(t, ";\n    float3 fD = ");
    final_input(t, cw0 & 0xFF, 1);
    put(t, ";\n    float fG = ");
    final_input(t, (cw1 >> 8) & 0xFF, 0);
    put(t, ";\n");
    put(t, "    return saturate(float4(fA * fB + (1.0 - fA) * fC + fD, fG));\n}\n");
}

/* Texture stage t into T<t>. */
static void emit_stage(NvsgText *t, const NvsgCombiner *k, int s)
{
    unsigned mode = nvsg_stage_mode(k, s);
    int src = nvsg_stage_source(k, s);
    switch (mode) {
    case 0:
        put(t, "    float4 T%d = float4(0.0);\n", s);
        break;
    case 1:
        put(t, "    float4 T%d;\n    {\n        float4 q = in.t%d;\n", s, s);
        put(t, "        float2 st = abs(q.w) > 1e-8 ? q.xy / q.w : q.xy;\n");
        put(t, "        T%d = nv_tex2d(tex%d, smp%d, st * u.tscale[%d].xy, u.border[%d], u.bmask[%d]);\n    }\n",
            s, s, s, s, s, s);
        break;
    case 3:
        put(t, "    float4 T%d = tex%d.sample(smp%d, in.t%d.xyz);\n", s, s, s, s);
        break;
    case 4:
        put(t, "    float4 T%d = saturate(in.t%d);\n", s, s);
        break;
    case 5:
        put(t, "    if (any(in.t%d < 0.0)) discard_fragment();\n    float4 T%d = float4(0.0);\n", s, s);
        break;
    case 15:
    case 16:
        if (s == 0)
            put(t, "    float4 T0 = float4(0.0);\n");
        else
            put(t, "    float4 T%d = nv_tex2d(tex%d, smp%d, T%d.%s, u.border[%d], u.bmask[%d]);\n",
                s, s, s, src, mode == 15 ? "ar" : "gb", s, s);
        break;
    default:
        if (mode <= 18)   /* 2 PROJECT3D; bump, BRDF and dot-product modes sample as 2D */
            put(t, "    float4 T%d = nv_tex2d(tex%d, smp%d, in.t%d.xy * u.tscale[%d].xy, u.border[%d], u.bmask[%d]);\n",
                s, s, s, s, s, s, s);
        else
            put(t, "    float4 T%d = float4(0.0);\n", s);
        break;
    }
}

int nvsg_fragment_msl(NvsgText *out, const NvsgCombiner *k, int atest_round)
{
    int s;
    put(out, "%s", kPrelude);
    put(out,
        "static float4 nv_tex2d(texture2d<float> tx, sampler sm, float2 st, float4 border, uint bm) {\n"
        "    float4 c = tx.sample(sm, st);\n"
        "    bool off = ((bm & 1u) != 0 && (st.x < 0.0 || st.x > 1.0)) ||\n"
        "               ((bm & 2u) != 0 && (st.y < 0.0 || st.y > 1.0));\n"
        "    return off ? border : c;\n"
        "}\n");
    put(out,
        "static bool nv_alpha_pass(float a, constant NvFUni& u) {\n"
        "    float a8 = %s;\n"
        "    float ref = u.atest.y;\n"
        "    switch (uint(u.atest.x)) {\n"
        "    case 0x200u: return false;\n"
        "    case 0x201u: return a8 < ref;\n"
        "    case 0x202u: return a8 == ref;\n"
        "    case 0x203u: return a8 <= ref;\n"
        "    case 0x204u: return a8 > ref;\n"
        "    case 0x205u: return a8 != ref;\n"
        "    case 0x206u: return a8 >= ref;\n"
        "    default: return true;\n"
        "    }\n"
        "}\n", atest_round ? "round(a * 255.0)" : "a * 255.0");
    emit_combine(out, k);
    put(out, "fragment float4 nv_fs(NvVOut in [[stage_in]], constant NvFUni& u [[buffer(0)]]");
    for (s = 0; s < 4; s++) {
        int kind = nvsg_stage_texture(k, s);
        if (kind == NVSG_TEX_2D)
            put(out, ",\n                     texture2d<float> tex%d [[texture(%d)]], sampler smp%d [[sampler(%d)]]",
                s, s, s, s);
        else if (kind == NVSG_TEX_CUBE)
            put(out, ",\n                     texturecube<float> tex%d [[texture(%d)]], sampler smp%d [[sampler(%d)]]",
                s, s, s, s);
    }
    put(out, ") {\n");
    put(out, "    if (u.zcull.x > 0.5 && in.zw.y > 0.0) {\n"
             "        float z = in.zw.x / in.zw.y;\n"
             "        if (z < u.zcull.y || z > u.zcull.z) discard_fragment();\n"
             "    }\n");
    for (s = 0; s < 4; s++)
        emit_stage(out, k, s);
    put(out, "    float4 o = nv_combine(in.d0, in.d1, T0, T1, T2, T3, in.fog, u);\n");
    put(out, "    if (!nv_alpha_pass(o.a, u)) discard_fragment();\n");
    put(out, "    return o;\n}\n");
    return !out->failed;
}
