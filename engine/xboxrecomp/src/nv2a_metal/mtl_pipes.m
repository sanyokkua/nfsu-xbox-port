/*
 * mtl_pipes.m -- shader programs and render pipelines (see mtl_pipes.h).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 sanyokkua and contributors
 *
 * Programs: a vertex library and a fragment library, each compiled once per distinct
 * source text (programs that share a vertex program or a combiner state share that
 * half). Compiles and pipeline builds use Metal's asynchronous calls; their completion
 * handlers only publish the result, the render thread picks it up at its next lookup.
 *
 * Cache file, version 1 (little endian):
 *   header  "NFSU1MTL", u32 version = 1, u32 0
 *   record  u32 tag, u32 payload bytes, payload, u32 FNV-1a of the payload
 *   'PROG'  u32 instruction count (0: fixed function), u32 combiner key[37], u32 slots[count][4]
 *   'PIPE'  u64 vertex key, u32 combiner key[37], u8 blend, src, dst, op, mask, depth, fmt[16], u8 pad[2]
 * A file of another version is replaced; reading stops at the first damaged record and the
 * file is cut there before the next append.
 */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "mtl_pipes.h"

#define LOG(...) fprintf(stderr, "  [MTL] " __VA_ARGS__)

enum { ST_PENDING = 1, ST_READY = 2, ST_FAILED = 3 };

@interface MpLib : NSObject {
@public
    uint64_t hash;
    int state;                       /* atomic */
    id<MTLLibrary> lib;
}
@end
@implementation MpLib
@end

@interface MpProg : NSObject {
@public
    NvsgCombiner ck;
    uint64_t vkey;
    uint32_t count;
    uint32_t *ins;
    MpLib *vl, *fl;
    id<MTLFunction> vf, ff;
    int state;                       /* render thread only */
}
@end
@implementation MpProg
- (void)dealloc { free(ins); }
@end

@interface MpPipe : NSObject {
@public
    MpPipeKey key;
    int state;                       /* atomic */
    id<MTLRenderPipelineState> pso;
}
@end
@implementation MpPipe
@end

/* ---- open-addressing index: 64-bit hash -> object, grows at half load ---- */
typedef struct {
    uint64_t *h;
    void **v;
    uint32_t cap, n;
} Index;

static void index_put(Index *ix, uint64_t h, void *v);

static void index_grow(Index *ix)
{
    Index old = *ix;
    uint32_t i;
    ix->cap = old.cap ? old.cap * 2 : 1024;
    ix->h = calloc(ix->cap, sizeof *ix->h);
    ix->v = calloc(ix->cap, sizeof *ix->v);
    ix->n = 0;
    for (i = 0; i < old.cap; i++)
        if (old.v[i])
            index_put(ix, old.h[i], old.v[i]);
    free(old.h);
    free(old.v);
}

static void index_put(Index *ix, uint64_t h, void *v)
{
    uint32_t i;
    if ((ix->n + 1) * 2 > ix->cap)
        index_grow(ix);
    for (i = (uint32_t)h & (ix->cap - 1); ix->v[i]; i = (i + 1) & (ix->cap - 1))
        ;
    ix->h[i] = h;
    ix->v[i] = v;
    ix->n++;
}

/* First slot with hash h at or after *cursor (start *cursor = UINT32_MAX); NULL at the end. */
static void *index_next(const Index *ix, uint64_t h, uint32_t *cursor)
{
    uint32_t i;
    if (!ix->cap)
        return NULL;
    i = *cursor == UINT32_MAX ? (uint32_t)h & (ix->cap - 1) : (*cursor + 1) & (ix->cap - 1);
    for (; ix->v[i]; i = (i + 1) & (ix->cap - 1))
        if (ix->h[i] == h) {
            *cursor = i;
            return ix->v[i];
        }
    return NULL;
}

static uint64_t fnv64(const void *p, size_t n, uint64_t h)
{
    const uint8_t *b = p;
    while (n--)
        h = (h ^ *b++) * 0x100000001b3ull;
    return h;
}

static uint32_t fnv32(const void *p, size_t n)
{
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    while (n--)
        h = (h ^ *b++) * 16777619u;
    return h;
}

/* ---- state ---- */
static struct {
    id<MTLDevice> dev;
    MTLCompileOptions *opts;
    int atest_round, trace;
    NSMutableArray *all;                /* keeps every object alive */
    Index libs, progs, pipes;
    MpProg *last_prog;
    MpPipe *last_pipe;
    int outstanding;                    /* async jobs in flight (atomic) */
    int prewarming;
    uint32_t ready_programs, logged_hundreds, failures_logged;
    MpFrameStats frame;
    /* cache file */
    char *path;
    NSMutableData *pending;
    dispatch_queue_t writer;
    long cut_at;                        /* >= 0: truncate there before the next append */
    int need_header;
    uint8_t *file;                      /* what was read at start */
    size_t file_len;
    int file_bad;
} S;

static const uint8_t kMagic[8] = { 'N', 'F', 'S', 'U', '1', 'M', 'T', 'L' };
#define CACHE_VERSION 1u
#define TAG_PROG 0x474F5250u
#define TAG_PIPE 0x45504950u

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

/* ======================================================================
 * Cache file
 * ====================================================================== */

static void record(uint32_t tag, const void *a, size_t an, const void *b, size_t bn)
{
    uint32_t len = (uint32_t)(an + bn), sum;
    uint8_t *tmp;
    if (!S.path || S.prewarming)
        return;
    tmp = malloc(len ? len : 1);
    memcpy(tmp, a, an);
    if (bn)
        memcpy(tmp + an, b, bn);
    sum = fnv32(tmp, len);
    [S.pending appendBytes:&tag length:4];
    [S.pending appendBytes:&len length:4];
    [S.pending appendBytes:tmp length:len];
    [S.pending appendBytes:&sum length:4];
    free(tmp);
}

static void load_file(void)
{
    FILE *f = fopen(S.path, "rb");
    long n;
    if (!f) {
        S.need_header = 1;
        return;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    rewind(f);
    if (n < 16 || n > (64l << 20)) {
        fclose(f);
        S.need_header = 1;
        S.cut_at = 0;
        return;
    }
    S.file = malloc((size_t)n);
    S.file_len = fread(S.file, 1, (size_t)n, f);
    fclose(f);
    {
        uint32_t ver;
        memcpy(&ver, S.file + 8, 4);
        if (memcmp(S.file, kMagic, 8) || ver != CACHE_VERSION) {
            free(S.file);
            S.file = NULL;
            S.file_len = 0;
            S.need_header = 1;
            S.cut_at = 0;           /* another format: start again */
        }
    }
}

/* Walk the records: fn(tag, payload, len). Marks where a damaged tail starts. */
static void walk(void (*fn)(uint32_t, const uint8_t *, uint32_t))
{
    size_t at = 16;
    while (S.file && at + 12 <= S.file_len) {
        uint32_t tag, len, sum;
        memcpy(&tag, S.file + at, 4);
        memcpy(&len, S.file + at + 4, 4);
        if (len > S.file_len || at + 12 + len > S.file_len)
            break;
        memcpy(&sum, S.file + at + 8 + len, 4);
        if (sum != fnv32(S.file + at + 8, len) || (tag != TAG_PROG && tag != TAG_PIPE))
            break;
        fn(tag, S.file + at + 8, len);
        at += 12 + len;
    }
    if (S.file && at != S.file_len) {
        S.file_bad = 1;
        S.cut_at = (long)at;
    }
}

static void write_out(NSData *d)
{
    const char *path = S.path;
    long cut = S.cut_at;
    int header = S.need_header;
    S.cut_at = -1;
    S.need_header = 0;
    dispatch_async(S.writer, ^{
        int fd = open(path, O_WRONLY | O_CREAT, 0644);
        if (fd < 0)
            return;
        if (header || cut == 0) {
            uint8_t h[16] = { 0 };
            uint32_t v = CACHE_VERSION;
            memcpy(h, kMagic, 8);
            memcpy(h + 8, &v, 4);
            ftruncate(fd, 0);
            write(fd, h, sizeof h);
        } else if (cut > 0) {
            ftruncate(fd, cut);
        }
        lseek(fd, 0, SEEK_END);
        write(fd, d.bytes, d.length);
        close(fd);
    });
}

/* ======================================================================
 * Libraries and programs
 * ====================================================================== */

static void job_done(void) { __atomic_sub_fetch(&S.outstanding, 1, __ATOMIC_RELEASE); }

static MpLib *library(const NvsgText *t)
{
    uint64_t h = fnv64(t->s, t->len, 0xcbf29ce484222325ull);
    uint32_t cur = UINT32_MAX;
    MpLib *l;
    void *v;
    if ((v = index_next(&S.libs, h, &cur)))
        return (__bridge MpLib *)v;
    l = [MpLib new];
    l->hash = h;
    l->state = ST_PENDING;
    [S.all addObject:l];
    index_put(&S.libs, h, (__bridge void *)l);
    __atomic_add_fetch(&S.outstanding, 1, __ATOMIC_ACQ_REL);
    {
        NSString *src = [[NSString alloc] initWithBytes:t->s length:t->len encoding:NSUTF8StringEncoding];
        int trace = S.trace;
        [S.dev newLibraryWithSource:src options:S.opts
                  completionHandler:^(id<MTLLibrary> lib, NSError *err) {
            if (lib) {
                l->lib = lib;
                __atomic_store_n(&l->state, ST_READY, __ATOMIC_RELEASE);
            } else {
                LOG("shader failed: %s\n", err.localizedDescription.UTF8String);
                if (trace)
                    fprintf(stderr, "%s\n", src.UTF8String);
                __atomic_store_n(&l->state, ST_FAILED, __ATOMIC_RELEASE);
            }
            job_done();
        }];
    }
    return l;
}

static uint64_t prog_hash(const NvsgCombiner *ck, uint64_t vkey)
{
    return fnv64(ck, sizeof *ck, 0xcbf29ce484222325ull ^ (vkey * 0x9E3779B97F4A7C15ull));
}

static MpProg *find_prog(const NvsgCombiner *ck, uint64_t vkey, uint64_t h)
{
    uint32_t cur = UINT32_MAX;
    void *v;
    while ((v = index_next(&S.progs, h, &cur))) {
        MpProg *p = (__bridge MpProg *)v;
        if (p->vkey == vkey && !memcmp(&p->ck, ck, sizeof *ck))
            return p;
    }
    return nil;
}

static MpProg *new_prog(const NvsgCombiner *ck, uint64_t vkey, const uint32_t (*ins)[4], unsigned count, uint64_t h)
{
    MpProg *p = [MpProg new];
    NvsgText vt = { 0 }, ft = { 0 };
    p->ck = *ck;
    p->vkey = vkey;
    p->count = count;
    if (count) {
        p->ins = malloc(count * 16u);
        memcpy(p->ins, ins, count * 16u);
    }
    if (nvsg_vertex_msl(&vt, ins, count) && nvsg_fragment_msl(&ft, ck, S.atest_round)) {
        p->vl = library(&vt);
        p->fl = library(&ft);
    } else {
        LOG("shader generation failed (vertex program %016llX)\n", (unsigned long long)vkey);
        p->state = ST_FAILED;
    }
    nvsg_text_free(&vt);
    nvsg_text_free(&ft);
    [S.all addObject:p];
    index_put(&S.progs, h, (__bridge void *)p);
    {
        uint8_t head[4 + sizeof *ck];
        memcpy(head, &p->count, 4);
        memcpy(head + 4, ck, sizeof *ck);
        record(TAG_PROG, head, sizeof head, ins, count * 16u);
    }
    return p;
}

/* Pick up finished libraries; make the functions. */
static void settle(MpProg *p)
{
    int vs, fs;
    if (p->state)
        return;
    vs = __atomic_load_n(&p->vl->state, __ATOMIC_ACQUIRE);
    fs = __atomic_load_n(&p->fl->state, __ATOMIC_ACQUIRE);
    if (vs == ST_FAILED || fs == ST_FAILED) {
        p->state = ST_FAILED;
        return;
    }
    if (vs != ST_READY || fs != ST_READY)
        return;
    p->vf = [p->vl->lib newFunctionWithName:@"nv_vs"];
    p->ff = [p->fl->lib newFunctionWithName:@"nv_fs"];
    if (!p->vf || !p->ff) {
        LOG("function %s: missing\n", p->vf ? "nv_fs" : "nv_vs");
        p->state = ST_FAILED;
        return;
    }
    p->state = ST_READY;
    S.ready_programs++;
    S.frame.programs++;
}

MpProgram *mp_program(const NvsgCombiner *ck, uint64_t vkey, const uint32_t (*ins)[4], unsigned count)
{
    MpProg *p = S.last_prog;
    if (!p || p->vkey != vkey || memcmp(&p->ck, ck, sizeof *ck)) {
        uint64_t h = prog_hash(ck, vkey);
        p = find_prog(ck, vkey, h);
        if (!p) {
            double t0 = now_ms();
            p = new_prog(ck, vkey, ins, count, h);
            S.frame.ms += now_ms() - t0;
        }
        S.last_prog = p;
    }
    if (p->state == ST_READY)
        return (__bridge MpProgram *)p;
    settle(p);
    if (p->state == ST_READY)
        return (__bridge MpProgram *)p;
    if (!p->state)
        S.frame.waits++;
    return NULL;
}

id<MTLFunction> mp_program_vertex(MpProgram *p) { return ((__bridge MpProg *)p)->vf; }
id<MTLFunction> mp_program_fragment(MpProgram *p) { return ((__bridge MpProg *)p)->ff; }

/* ======================================================================
 * Pipelines
 * ====================================================================== */

static MTLRenderPipelineDescriptor *describe(const MpPipeKey *k)
{
    MpProg *p = (__bridge MpProg *)k->prog;
    MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
    MTLVertexDescriptor *vd = [MTLVertexDescriptor vertexDescriptor];
    MTLRenderPipelineColorAttachmentDescriptor *c = d.colorAttachments[0];
    int a;
    for (a = 0; a < 16; a++) {
        vd.attributes[a].bufferIndex = (NSUInteger)a;
        vd.attributes[a].offset = 0;
        if (k->fmt[a] == MP_FMT_CONSTANT) {
            vd.attributes[a].format = MTLVertexFormatFloat4;
            vd.layouts[a].stride = 16;
            vd.layouts[a].stepFunction = MTLVertexStepFunctionConstant;
            vd.layouts[a].stepRate = 0;
        } else {
            vd.attributes[a].format = (MTLVertexFormat)k->fmt[a];
            vd.layouts[a].stride = MTLBufferLayoutStrideDynamic;
            vd.layouts[a].stepFunction = MTLVertexStepFunctionPerVertex;
            vd.layouts[a].stepRate = 1;
        }
    }
    d.vertexFunction = p->vf;
    d.fragmentFunction = p->ff;
    d.vertexDescriptor = vd;
    c.pixelFormat = MTLPixelFormatBGRA8Unorm;
    c.writeMask = k->mask;
    if (k->blend) {
        c.blendingEnabled = YES;
        c.sourceRGBBlendFactor = c.sourceAlphaBlendFactor = (MTLBlendFactor)k->src;
        c.destinationRGBBlendFactor = c.destinationAlphaBlendFactor = (MTLBlendFactor)k->dst;
        c.rgbBlendOperation = c.alphaBlendOperation = (MTLBlendOperation)k->op;
    }
    if (k->depth) {
        d.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float_Stencil8;
        d.stencilAttachmentPixelFormat = MTLPixelFormatDepth32Float_Stencil8;
    }
    return d;
}

static uint64_t pipe_hash(const MpPipeKey *k) { return fnv64(k, sizeof *k, 0xcbf29ce484222325ull); }

id<MTLRenderPipelineState> mp_pipeline(const MpPipeKey *k)
{
    MpPipe *e = S.last_pipe;
    if (!e || memcmp(&e->key, k, sizeof *k)) {
        uint64_t h = pipe_hash(k);
        uint32_t cur = UINT32_MAX;
        void *v;
        e = nil;
        while ((v = index_next(&S.pipes, h, &cur)))
            if (!memcmp(&((__bridge MpPipe *)v)->key, k, sizeof *k)) {
                e = (__bridge MpPipe *)v;
                break;
            }
        if (!e) {
            double t0 = now_ms();
            MpProg *p = (__bridge MpProg *)k->prog;
            MpPipe *n = [MpPipe new];
            n->key = *k;
            n->state = ST_PENDING;
            [S.all addObject:n];
            index_put(&S.pipes, h, (__bridge void *)n);
            __atomic_add_fetch(&S.outstanding, 1, __ATOMIC_ACQ_REL);
            [S.dev newRenderPipelineStateWithDescriptor:describe(k)
                                      completionHandler:^(id<MTLRenderPipelineState> pso, NSError *err) {
                if (pso) {
                    n->pso = pso;
                    __atomic_store_n(&n->state, ST_READY, __ATOMIC_RELEASE);
                } else {
                    LOG("pipeline creation failed: %s\n", err.localizedDescription.UTF8String);
                    __atomic_store_n(&n->state, ST_FAILED, __ATOMIC_RELEASE);
                }
                job_done();
            }];
            {
                uint8_t rec[8 + sizeof(NvsgCombiner) + 24] = { 0 };
                memcpy(rec, &p->vkey, 8);
                memcpy(rec + 8, &p->ck, sizeof p->ck);
                rec[8 + sizeof p->ck + 0] = k->blend;
                rec[8 + sizeof p->ck + 1] = k->src;
                rec[8 + sizeof p->ck + 2] = k->dst;
                rec[8 + sizeof p->ck + 3] = k->op;
                rec[8 + sizeof p->ck + 4] = k->mask;
                rec[8 + sizeof p->ck + 5] = k->depth;
                memcpy(rec + 8 + sizeof p->ck + 6, k->fmt, 16);
                record(TAG_PIPE, rec, sizeof rec, NULL, 0);
            }
            S.frame.pipelines++;
            S.frame.ms += now_ms() - t0;
            e = n;
        }
        S.last_pipe = e;
    }
    if (__atomic_load_n(&e->state, __ATOMIC_ACQUIRE) == ST_READY)
        return e->pso;
    if (e->state == ST_PENDING)
        S.frame.waits++;
    return nil;
}

/* ======================================================================
 * Start, prewarm, flip
 * ====================================================================== */

void mp_init(id<MTLDevice> dev, MTLCompileOptions *opts, int atest_round, const char *cache_path, int trace)
{
    S.dev = dev;
    S.opts = opts;
    S.atest_round = atest_round;
    S.trace = trace;
    S.all = [NSMutableArray array];
    S.cut_at = -1;
    if (cache_path) {
        S.path = strdup(cache_path);
        S.pending = [NSMutableData data];
        S.writer = dispatch_queue_create("nv2a.mtl.cache", DISPATCH_QUEUE_SERIAL);
        load_file();
    }
}

static void wait_jobs(void)
{
    double t0 = now_ms();
    while (__atomic_load_n(&S.outstanding, __ATOMIC_ACQUIRE) > 0 && now_ms() - t0 < 120000.0)
        usleep(1000);
}

static uint32_t s_pw_programs, s_pw_pipes;

static void prewarm_program(uint32_t tag, const uint8_t *p, uint32_t len)
{
    uint32_t count;
    NvsgCombiner ck;
    if (tag != TAG_PROG || len < 4 + sizeof ck)
        return;
    memcpy(&count, p, 4);
    if (len != 4 + sizeof ck + count * 16u || count > 136)
        return;
    memcpy(&ck, p + 4, sizeof ck);
    {
        uint32_t (*ins)[4] = count ? malloc(count * 16u) : NULL;
        uint64_t vkey;
        if (count)
            memcpy(ins, p + 4 + sizeof ck, count * 16u);
        vkey = count ? nvsg_vp_hash((const uint32_t (*)[4])ins, count) : 0;
        if (!find_prog(&ck, vkey, prog_hash(&ck, vkey))) {
            mp_program(&ck, vkey, (const uint32_t (*)[4])ins, count);
            s_pw_programs++;
        }
        free(ins);
    }
}

static void prewarm_pipe(uint32_t tag, const uint8_t *p, uint32_t len)
{
    uint64_t vkey;
    NvsgCombiner ck;
    MpProg *prog;
    MpPipeKey k;
    const uint8_t *f;
    if (tag != TAG_PIPE || len != 8 + sizeof ck + 24)
        return;
    memcpy(&vkey, p, 8);
    memcpy(&ck, p + 8, sizeof ck);
    prog = find_prog(&ck, vkey, prog_hash(&ck, vkey));
    if (!prog)
        return;
    settle(prog);
    if (prog->state != ST_READY)
        return;
    f = p + 8 + sizeof ck;
    memset(&k, 0, sizeof k);
    k.prog = (__bridge MpProgram *)prog;
    k.blend = f[0];
    k.src = f[1];
    k.dst = f[2];
    k.op = f[3];
    k.mask = f[4];
    k.depth = f[5];
    memcpy(k.fmt, f + 6, 16);
    mp_pipeline(&k);
    s_pw_pipes++;
}

void mp_prewarm(void)
{
    double t0 = now_ms(), t1;
    uint32_t libs0;
    if (!S.file) {
        if (S.path)
            LOG("prewarm: no cache yet (%s)\n", S.path);
        return;
    }
    S.prewarming = 1;
    libs0 = S.libs.n;
    walk(prewarm_program);
    wait_jobs();
    t1 = now_ms();
    walk(prewarm_pipe);
    wait_jobs();
    S.prewarming = 0;
    LOG("prewarm: %u programs (%u libraries compiled), %u pipelines in %.0f ms (programs %.0f ms)%s\n",
        s_pw_programs, S.libs.n - libs0, s_pw_pipes, now_ms() - t0, t1 - t0,
        S.file_bad ? " (a file ends in a bad record)" : "");
    free(S.file);
    S.file = NULL;
    memset(&S.frame, 0, sizeof S.frame);
}

void mp_flip(void)
{
    if (S.ready_programs / 100 > S.logged_hundreds) {
        S.logged_hundreds = S.ready_programs / 100;
        LOG("%u shader programs compiled (%u live)\n", S.ready_programs, S.progs.n);
    }
    if (S.pending.length) {
        NSData *d = [S.pending copy];
        [S.pending setLength:0];
        write_out(d);
    }
}

void mp_finish(void)
{
    if (!S.writer)
        return;
    mp_flip();
    dispatch_sync(S.writer, ^{});
}

void mp_take_frame_stats(MpFrameStats *out)
{
    *out = S.frame;
    memset(&S.frame, 0, sizeof S.frame);
}
