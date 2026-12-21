/* SPDX-License-Identifier: MIT */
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
    /* 16:9: a sixth of the 640 width, to the 16:9 edge (as before) */
    CHECK(fabsf(nfsu1_hud_shift(279.0f, 16.0f / 9.0f) + 640.0f / 6.0f) < 1e-3f);
    CHECK(nfsu1_hud_shift(280.0f, 16.0f / 9.0f) == 0.0f);
    CHECK(nfsu1_hud_shift(300.0f, 16.0f / 9.0f) == 0.0f);
    CHECK(nfsu1_hud_shift(360.0f, 16.0f / 9.0f) == 0.0f);
    CHECK(fabsf(nfsu1_hud_shift(361.0f, 16.0f / 9.0f) - 640.0f / 6.0f) < 1e-3f);
    /* 16:10: 320 * (1.6 * 0.75 - 1) = 64 */
    CHECK(fabsf(nfsu1_hud_shift(100.0f, 1.6f) + 64.0f) < 1e-3f);
    CHECK(fabsf(nfsu1_hud_shift(500.0f, 1.6f) - 64.0f) < 1e-3f);
    /* 4:3: nothing moves */
    CHECK(nfsu1_hud_shift(0.0f, 4.0f / 3.0f) == 0.0f && nfsu1_hud_shift(640.0f, 4.0f / 3.0f) == 0.0f);
}

static void test_detail(void)
{
    /* the size the game sees: unchanged at x1, multiplied above, 0 and negatives (not in view) kept */
    CHECK(nfsu1_detail_size(17, 1.0f) == 17 && nfsu1_detail_size(17, 4.0f) == 68 && nfsu1_detail_size(1, 2.0f) == 2);
    CHECK(nfsu1_detail_size(0, 4.0f) == 0 && nfsu1_detail_size(-5, 4.0f) == -5);
    CHECK(nfsu1_detail_size(2000000000, 4.0f) == 2000000000);       /* no overflow */
    /* out of range factors act as the original */
    CHECK(nfsu1_detail_size(17, 0.0f) == 17 && nfsu1_detail_size(17, 100.0f) == 17);
    CHECK(nfsu1_detail_factor("2") == 2.0f && nfsu1_detail_factor("4") == 4.0f && nfsu1_detail_factor("1") == 1.0f);
    CHECK(nfsu1_detail_factor("6") == 6.0f && nfsu1_detail_factor("8") == 8.0f && nfsu1_detail_size(17, 8.0f) == 136);
    CHECK(nfsu1_detail_factor(0) == 1.0f && nfsu1_detail_factor("x") == 1.0f && nfsu1_detail_factor("64") == 1.0f);
    CHECK(nfsu1_detail_factor("3") == 1.0f && nfsu1_detail_factor("16") == 1.0f);
}

static void test_step_lock(void)
{
    Nfsu1Lock s;
    int i, v;
    long long now;

    CHECK(nfsu1_interval_vblanks(1) == 1 && nfsu1_interval_vblanks(2) == 2 && nfsu1_interval_vblanks(3) == 4);
    CHECK(nfsu1_interval_vblanks(0) == 1 && nfsu1_interval_vblanks(7) == 1);
    CHECK(nfsu1_interval_field(1) == 1 && nfsu1_interval_field(2) == 2 && nfsu1_interval_field(4) == 3);
    CHECK(nfsu1_lock_dt(2) == (float)(2 * 1001.0 / 60000.0));      /* two NTSC vblanks: the Xbox's 30 fps frame */
    CHECK(nfsu1_lock_dt(1) == (float)(1001.0 / 60000.0));

    /* On time: the game thread is quick, so each present arrives just after the previous flip and asks for the
     * title's interval; the picture is due 2 vblanks after the last. */
    nfsu1_lock_reset(&s);
    now = 100;
    for (i = 0; i < 10; i++) {
        nfsu1_lock_step(&s, now, 2);
        v = nfsu1_lock_flip(&s, now, 2);
        CHECK(v == 2);
        now = s.due;                                   /* the flip lands at due; the next frame starts there */
    }
    CHECK(s.late == 0 && s.dropped == 0 && s.due == 100 + 2 * 10);

    /* One frame 3 vblanks late: flips after it go out after 1 vblank until the steps owed are back on time. */
    nfsu1_lock_reset(&s);
    nfsu1_lock_step(&s, 0, 2);
    CHECK(nfsu1_lock_flip(&s, 0, 2) == 2);             /* due 2 */
    nfsu1_lock_step(&s, 2, 2);                         /* due 4, but the frame takes until vblank 6 */
    CHECK(nfsu1_lock_flip(&s, 6, 2) == 1);             /* flips at 7: 3 behind */
    nfsu1_lock_step(&s, 7, 2);                         /* due 6 */
    CHECK(nfsu1_lock_flip(&s, 7, 2) == 1);             /* flips at 8: 2 behind */
    nfsu1_lock_step(&s, 8, 2);                         /* due 8 */
    CHECK(nfsu1_lock_flip(&s, 8, 2) == 1);             /* flips at 9: 1 behind */
    nfsu1_lock_step(&s, 9, 2);                         /* due 10 */
    CHECK(nfsu1_lock_flip(&s, 9, 2) == 1);             /* flips at 10: on time */
    nfsu1_lock_step(&s, 10, 2);                        /* due 12 */
    CHECK(nfsu1_lock_flip(&s, 10, 2) == 2);            /* back to the title's interval */
    CHECK(s.dropped == 0 && s.late == 4);

    /* A long stall (a load): more than 4 steps behind is given up, not caught up. */
    nfsu1_lock_reset(&s);
    nfsu1_lock_step(&s, 0, 2);
    CHECK(nfsu1_lock_flip(&s, 300, 2) == 1);
    CHECK(s.dropped == 299 && s.due == 301);
    nfsu1_lock_step(&s, 301, 2);
    CHECK(nfsu1_lock_flip(&s, 301, 2) == 2);

    /* The front end asks for 1 vblank: never shorter than that, same rules. */
    nfsu1_lock_reset(&s);
    nfsu1_lock_step(&s, 50, 1);
    CHECK(nfsu1_lock_flip(&s, 50, 1) == 1 && s.due == 51);
}

static void test_pause(void)
{
    Nfsu1Pause s = { 0, 0, 0 };
    int ev, i;
    unsigned b;

    /* nothing open: nothing pressed */
    CHECK(nfsu1_pause_read(&s, 0, 0, 1, 0, &ev) == 0 && ev == NFSU1_PEV_NONE);
    /* opened while driving: Start at once, until the title pauses, then confirmed */
    CHECK(nfsu1_pause_read(&s, 1, 1, 1, 0, &ev) == 0x10 && ev == NFSU1_PEV_PRESSED);
    CHECK(nfsu1_pause_read(&s, 1, 1, 1, 0, &ev) == 0x10 && ev == NFSU1_PEV_NONE);
    CHECK(nfsu1_pause_read(&s, 1, 1, 0, 1, &ev) == 0 && ev == NFSU1_PEV_CONFIRMED);
    /* still open, already decided: nothing more */
    for (i = 0; i < 50; i++)
        CHECK(nfsu1_pause_read(&s, 1, 1, 0, 1, &ev) == 0 && ev == NFSU1_PEV_NONE);
    /* closed and opened again while the title's own pause is on: no press (never un-pause) */
    CHECK(nfsu1_pause_read(&s, 1, 0, 0, 1, &ev) == 0);
    CHECK(nfsu1_pause_read(&s, 2, 1, 0, 1, &ev) == 0 && ev == NFSU1_PEV_SKIPPED);
    /* opened outside a running race (front end, countdown, results): no press */
    CHECK(nfsu1_pause_read(&s, 3, 1, 0, 0, &ev) == 0 && ev == NFSU1_PEV_SKIPPED);
    /* Start held at most 3 reads; no pause within 30 more: not confirmed, no retry */
    CHECK(nfsu1_pause_read(&s, 4, 1, 1, 0, &ev) == 0x10 && ev == NFSU1_PEV_PRESSED);
    CHECK(nfsu1_pause_read(&s, 4, 1, 1, 0, &ev) == 0x10);
    CHECK(nfsu1_pause_read(&s, 4, 1, 1, 0, &ev) == 0x10);
    for (i = 0, b = 0; i < 29; i++) {
        b |= nfsu1_pause_read(&s, 4, 1, 1, 0, &ev);
        CHECK(ev == NFSU1_PEV_NONE);
    }
    CHECK(b == 0);
    CHECK(nfsu1_pause_read(&s, 4, 1, 1, 0, &ev) == 0 && ev == NFSU1_PEV_NOT_CONFIRMED);
    CHECK(nfsu1_pause_read(&s, 4, 1, 1, 0, &ev) == 0 && ev == NFSU1_PEV_NONE);
    /* closed before the game thread read: the open is never acted on */
    CHECK(nfsu1_pause_read(&s, 5, 0, 1, 0, &ev) == 0 && ev == NFSU1_PEV_NONE);
}

/* A pad replay row: "<step> <race step> <36 hex digits>". Anything else is no row (the loader then drops the
 * replay instead of shifting every later change). */
static void test_pad_row(void)
{
    unsigned long long step = 7;
    long race = 7;
    uint8_t pad[18];
    CHECK(nfsu1_pad_row("120 -1 000102030405060708090a0b0c0d0e0f10ff\n", &step, &race, pad));
    CHECK(step == 120 && race == -1 && pad[0] == 0 && pad[1] == 1 && pad[16] == 0x10 && pad[17] == 0xFF);
    CHECK(nfsu1_pad_row("5 33 000102030405060708090A0B0C0D0E0F10FF", &step, &race, pad) && step == 5 && race == 33);
    CHECK(pad[10] == 0x0A);
    step = 9;
    CHECK(!nfsu1_pad_row("6 33 0001020304050607080z0a0b0c0d0e0f10ff\n", &step, &race, pad));   /* not hex */
    CHECK(!nfsu1_pad_row("6 33 +1 0102030405060708090a0b0c0d0e0f10ff\n", &step, &race, pad));   /* a sign */
    CHECK(!nfsu1_pad_row("6 33 000102030405060708090a0b0c0d0e0f10\n", &step, &race, pad));      /* short */
    CHECK(!nfsu1_pad_row("6 33 000102030405060708090a0b0c0d0e0f10ff00\n", &step, &race, pad));  /* long */
    CHECK(!nfsu1_pad_row("6 000102030405060708090a0b0c0d0e0f10ff\n", &step, &race, pad));       /* no race */
    CHECK(!nfsu1_pad_row("x 1 000102030405060708090a0b0c0d0e0f10ff\n", &step, &race, pad));
    CHECK(!nfsu1_pad_row("6 1 000102030405060708090a0b0c0d0e0f10ff junk\n", &step, &race, pad));
    CHECK(!nfsu1_pad_row("6 1 000102030405060708090a0b0c0d0e0f10ff\rjunk\n", &step, &race, pad));  /* junk after a CR */
    CHECK(!nfsu1_pad_row("99999999999999999999999 1 000102030405060708090a0b0c0d0e0f10ff\n", &step, &race, pad));
    CHECK(!nfsu1_pad_row("", &step, &race, pad));
    CHECK(step == 9);                                          /* nothing written on a bad row */
    CHECK(nfsu1_pad_row("6 1 000102030405060708090a0b0c0d0e0f10ff\r\n", &step, &race, pad) && step == 6);  /* a CRLF row */
}

int main(void)
{
    test_saves();
    test_watchdog();
    test_hud();
    test_detail();
    test_step_lock();
    test_pause();
    test_pad_row();
    puts(s_failed ? "nfsu1_logic_test: FAILED" : "nfsu1_logic_test: ok");
    return s_failed;
}
