/* Copyright (c) 2026 sanyokkua and contributors. MIT License (see LICENSES/MIT.txt).
 * nfsu1_logic.c on a temporary save tree and on fake guest memory. */
#include "nfsu1_game.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

static int s_failed;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); s_failed = 1; } } while (0)

static void put(const char *root, const char *folder, const char *name, long mtime)
{
    char path[1024];
    struct timeval tv[2] = { { mtime, 0 }, { mtime, 0 } };
    FILE *f;
    snprintf(path, sizeof path, "%s/%s", root, folder);
    mkdir(path, 0700);
    snprintf(path, sizeof path, "%s/%s/%s", root, folder, name);
    f = fopen(path, "w");
    fputs("x", f);
    fclose(f);
    utimes(path, tv);
}

static void test_saves(void)
{
    char root[] = "/tmp/nfsu1-logic-XXXXXX", stem[32], long31[40], long32[40];
    memset(long31, 'a', 31); strcpy(long31 + 31, ".nfs");
    memset(long32, 'b', 32); strcpy(long32 + 32, ".nfs");
    CHECK(mkdtemp(root));

    CHECK(nfsu1_scan_saves(root, stem, sizeof stem) == 0 && stem[0] == 0);                 /* empty tree */
    CHECK(nfsu1_scan_saves("/nonexistent-nfsu1", stem, sizeof stem) == 0);
    put(root, "A", "OLD.nfs", 1000);
    put(root, "A", "mid.NFS", 2000);                       /* any case of the suffix */
    put(root, "A", "x.nf", 9000);                          /* not .nfs */
    put(root, "A", ".nfs", 9000);                          /* name shorter than 5 */
    put(root, "A", "notes.txt", 9000);
    put(root, ".hidden", "ghost.nfs", 9000);               /* dot folders are skipped */
    put(root, "B", long32, 9000);                          /* stem of 32 */
    CHECK(nfsu1_scan_saves(root, stem, sizeof stem) == 2);
    CHECK(!strcmp(stem, "mid"));
    put(root, "B", long31, 3000);                          /* stem of 31 counts and is the newest */
    CHECK(nfsu1_scan_saves(root, stem, sizeof stem) == 3);
    CHECK(strlen(stem) == 31 && stem[0] == 'a');
    put(root, "B", "tie.nfs", 3000);                       /* same time: one of the two */
    CHECK(nfsu1_scan_saves(root, stem, sizeof stem) == 4);
    CHECK(!strcmp(stem, "tie") || strlen(stem) == 31);
    CHECK(nfsu1_scan_saves(root, stem, 4) == 4);           /* a small buffer never overflows */
}

/* ---- watchdog on fake memory ---- */

static struct {
    unsigned char mem[0x4000];
    unsigned long long now;
    int state;          /* what timer_state reports */
    int signaled;
    int fired;
} g;

#define TABLE 0x1000u
static uint8_t r8(void *c, uint32_t va) { (void)c; return g.mem[va]; }
static uint16_t r16(void *c, uint32_t va) { uint16_t v; (void)c; memcpy(&v, g.mem + va, 2); return v; }
static uint32_t r32(void *c, uint32_t va) { uint32_t v; (void)c; memcpy(&v, g.mem + va, 4); return v; }
static void w32(void *c, uint32_t va, uint32_t v) { (void)c; memcpy(g.mem + va, &v, 4); }
static unsigned long long now(void *c) { (void)c; return g.now; }
static int tstate(void *c, uint32_t va, long long *ms, int *sig) { (void)c; (void)va; *ms = 0; *sig = g.signaled; return g.state; }
static void tfire(void *c, uint32_t va) { (void)c; (void)va; g.fired++; }

static void entry(int k, int active, unsigned id, unsigned long long due)
{
    uint32_t va = TABLE + k * NFSU1_TIMER_SIZE;
    g.mem[va + 0x30] = (uint8_t)active;
    memcpy(g.mem + va + 0x32, &(uint16_t){ (uint16_t)id }, 2);
    w32(NULL, va + 0x34, (uint32_t)due);
    w32(NULL, va + 0x38, (uint32_t)(due >> 32));
}

static void test_watchdog(void)
{
    static const Nfsu1WatchEnv env = { NULL, r8, r16, r32, w32, now, tstate, tfire };
    uint32_t seen[NFSU1_TIMER_ENTRIES] = { 0 };
    unsigned logged = 0;

    memset(&g, 0, sizeof g);
    g.now = 100000000ull;                                  /* 10 s */
    entry(0, 1, 7, 50000000ull);                           /* 5 s overdue */
    CHECK(nfsu1_watch_pass(&env, TABLE, seen, &logged) == 0);   /* first sight: remember */
    CHECK(nfsu1_watch_pass(&env, TABLE, seen, &logged) == 1);   /* second, same id: fire */
    CHECK(g.fired == 1 && r32(NULL, TABLE + 0x10C0) == 1 && logged == 1);
    CHECK(nfsu1_watch_pass(&env, TABLE, seen, &logged) == 0);   /* forgotten after firing */

    entry(0, 1, 7, 50000000ull);
    nfsu1_watch_pass(&env, TABLE, seen, &logged);
    entry(0, 1, 8, 50000000ull);                           /* another id: starts over */
    CHECK(nfsu1_watch_pass(&env, TABLE, seen, &logged) == 0);

    memset(seen, 0, sizeof seen); g.fired = 0;
    entry(0, 1, 0xFFFF, 50000000ull);                      /* the largest id */
    nfsu1_watch_pass(&env, TABLE, seen, &logged);
    CHECK(nfsu1_watch_pass(&env, TABLE, seen, &logged) == 1);

    memset(seen, 0, sizeof seen);
    entry(0, 1, 7, 85000000ull);                           /* 1.5 s overdue: not yet */
    nfsu1_watch_pass(&env, TABLE, seen, &logged);
    CHECK(nfsu1_watch_pass(&env, TABLE, seen, &logged) == 0);
    entry(0, 1, 7, 200000000ull);                          /* not due yet */
    nfsu1_watch_pass(&env, TABLE, seen, &logged);
    CHECK(nfsu1_watch_pass(&env, TABLE, seen, &logged) == 0);
    entry(0, 0, 7, 50000000ull);                           /* not active */
    nfsu1_watch_pass(&env, TABLE, seen, &logged);
    CHECK(nfsu1_watch_pass(&env, TABLE, seen, &logged) == 0);
    entry(0, 1, 7, 50000000ull);
    g.state = 1;                                           /* armed on the host */
    nfsu1_watch_pass(&env, TABLE, seen, &logged);
    CHECK(nfsu1_watch_pass(&env, TABLE, seen, &logged) == 0);
    g.state = -1;                                          /* no host event */
    nfsu1_watch_pass(&env, TABLE, seen, &logged);
    CHECK(nfsu1_watch_pass(&env, TABLE, seen, &logged) == 0);
    g.state = 0; g.signaled = 1;                           /* signalled */
    nfsu1_watch_pass(&env, TABLE, seen, &logged);
    CHECK(nfsu1_watch_pass(&env, TABLE, seen, &logged) == 0);

    g.signaled = 0; g.fired = 0; logged = 40;              /* log cap: still fires, no more lines */
    memset(seen, 0, sizeof seen);
    nfsu1_watch_pass(&env, TABLE, seen, &logged);
    CHECK(nfsu1_watch_pass(&env, TABLE, seen, &logged) == 1 && logged == 41);
}

static void test_hud(void)
{
    CHECK(fabsf(nfsu1_hud_shift(279.0f) + 640.0f / 6.0f) < 1e-4f);
    CHECK(nfsu1_hud_shift(280.0f) == 0.0f);
    CHECK(nfsu1_hud_shift(300.0f) == 0.0f);
    CHECK(nfsu1_hud_shift(360.0f) == 0.0f);
    CHECK(fabsf(nfsu1_hud_shift(361.0f) - 640.0f / 6.0f) < 1e-4f);
    CHECK(nfsu1_hud_shift(0.0f) < 0.0f && nfsu1_hud_shift(640.0f) > 0.0f);
}

int main(void)
{
    test_saves();
    test_watchdog();
    test_hud();
    puts(s_failed ? "nfsu1_logic_test: FAILED" : "nfsu1_logic_test: ok");
    return s_failed;
}
