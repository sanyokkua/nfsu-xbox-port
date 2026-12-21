/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 sanyokkua and contributors. MIT License (see LICENSES/MIT.txt).
 *
 * The game clock: the Xbox step lock (on by default) and its proof tools (off unless their variable is set).
 * docs/research/step-lock-30.md has the study; docs/PORTING.md "Game clock: Xbox step lock" the summary.
 *
 * Modes (read at start; the settings menu can switch 30 <-> 61 later, see adopt_mode):
 *   30 (default)           every game step gets the Xbox's frame time: the title's flip interval in NTSC vblanks,
 *                          2 in a race = 1001/30000 s, 1 in the front end. Flips are paced to the vblanks the steps
 *                          owe (nfsu1_lock_flip). The title's own arithmetic in sub_001410D0 turns that into ticks
 *                          exactly as on a console that never misses a frame (121/122/123 ticks in a race).
 *   61 (NFSU2_FPS60=1, the "60 fps (changes game)" tweak)  a constant frame time of 0.01672076 s (float
 *                          0x3C88F9FC) on every step, flipped every vblank: dt x 1.0167 is 68/4000 s, so the title's
 *                          rounding carry stays 0 and every step is 61 ticks (1.0167 x wall time). Not the Xbox's
 *                          step sequence: physics differ by about 1-3 % from the original. From the NFSU1 60 Hz
 *                          study (wip/step-lock-60).
 *   NFSU1_STEP_LOCK=0      test switch: the title's own wall-clock frame time (the port before the lock); also
 *                          =30 or =61 to force a mode.
 * In both modes the step thread's counter reads in a race follow the steps (nfsu1_steplock_clock, the step clock);
 * NFSU1_STEP_CLOCK=0 turns that off (test switch).
 *
 * Proof tools:
 *   NFSU1_STEP_LOG=<file>  one line per game step: step index, flow, race step, the frame time the title got, its
 *                          ticks, step and clocks, the player car; after '|' the parts that depend on the host
 *                          (vblank count, wall time). Compare runs with: cut -d'|' -f1
 *   NFSU1_PAD_STEPS=<script>  pad 1 input by race step instead of wall time: "step:buttons:steps,...", steps
 *                          counted from the green light (the first step whose race clock is running), buttons as
 *                          RECOMP_PAD_SCRIPT's. In a race it replaces pad 1's buttons, nothing pressed before the
 *                          green light (a wall-timed script still drives the menus).
 *   NFSU1_SEED=<hex>       (proof tool) the race's random numbers seeded with this instead of the wall clock.
 *   NFSU1_PROBE=1          print each code address that draws the race's random numbers or reads the clock in a race
 *                          (first time, with the green step and whether it is the step's thread); log rng= per step.
 *   NFSU1_STALL=<g>:<ms>   sleep that long after green step g (a deterministic host hitch, for proofs).
 *   NFSU1_MEMDUMP=<dir>:<step>,<step>...  guest RAM at those race steps, for finding state (diagnostic).
 *   NFSU1_FLIP_STATS=1     every 600 flips: the flip interval in vblanks (histogram) and in wall ms (p50/p95/max).
 *   NFSU1_PAD_RECORD=<file>  write pad 1 as the title reads it, one line each time it changes: game step, race step
 *                          (-1 outside a race), then the 18 bytes of XINPUT_GAMEPAD in hex. For replaying a person's
 *                          drive in tests.
 *   NFSU1_PAD_REPLAY=<file>  play such a file back instead of the pad: outside a race by game step, in a race by race
 *                          step (exact under the step lock).
 *   NFSU1_SHOTS=<stem>:<step>,<step>...  the picture of those race steps as <stem>_r<step>.bmp (the renderer writes it
 *                          at the next flip, with the RECOMP_GL_DUMP_SURF targets), for before/after comparisons.
 *   NFSU1_FREEZE=<r>       freeze and tweak, for render bugs: stop the game before the step after race step r (the
 *                          picture NFSU1_SHOTS's r shows; use with NFSU1_PAD_REPLAY or NFSU1_PAD_STEPS to get there)
 *                          and redraw the last frame the GPU received every 1/60 s (the executor replays its methods,
 *                          without fences, traps and flip counters), so draw controls show at once.
 *   NFSU1_DEBUG_CTL=<file> the control file, read again whenever it changes (also while running). One key=value a line:
 *                          renderer: hide=, only=, pick= <draw indices, a-b ranges>; match=shp:<stage word hex>;
 *                          view=final|v0|v1|t0|t1|t2|t3|fog|a|white (that input instead of the combiner's result);
 *                          blend=, ztest=, zwrite=, fog= <0|1>; vconst=<idx>:x,y,z,w; dump=<file> (the next frame's
 *                          draw list: index, prim, counts, stage word, vp slot, targets, blend, depth, fog, textures,
 *                          attribute pointers; consts=<idx list> adds those vertex constants). view and the
 *                          overrides act on the picked or matched draws, else all.
 *                          once per change: poke=<guest addr hex>:<bytes hex>; shot=<stem> (<stem>.bmp); step=1 (one
 *                          step, then hold again); run=1 (go on). Draw indices count from 0 in each frame.
 *
 * The hooks (nfsu1_hooks.c) call in from the game thread (step, flip) and the vblank handler (count). */
#include "nfsu1_game.h"

#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/stat.h>

#include <xbox/xboxrecomp.h>

#define G32(va) (*(volatile uint32_t *)((uint8_t *)xbox_GetMemoryOffset() + (uint32_t)(va)))
#define GF(va)  (*(volatile float *)((uint8_t *)xbox_GetMemoryOffset() + (uint32_t)(va)))

/* ---- guest addresses (see docs/research/step-lock-30.md) ------------------------------------------------------ */
#define FLOW_STATE      0x00283434u   /* 3 front end, 4 loading, 6 racing */
#define STEP_PLAYBACK   0x002CA14Cu   /* != 0: steps come from a recorded stream, not the frame time */
#define STEP_TICKS      0x002CA428u   /* step, 1/3600 s */
#define STEP_SECONDS    0x00253164u   /* step, seconds (float) */
#define STEP_COUNT      0x002CA434u
#define GAME_CLOCK      0x002CA448u   /* 1/4000 s */
#define CLOCK_60HZ      0x00253144u
#define STEP_CARRY      0x002CA430u   /* float: what the last step's rounding left over */
#define STEP_ACC_60HZ   0x002CA42Cu   /* float: sub_00141200's remainder below 1/60 s */

static int  s_init, s_lock, s_mult = 1, s_forced;
volatile int nfsu1_fps60_want = -1;  /* the settings menu: 0 = 30 fps, 1 = the 60 fps tweak; -1 = not set */
static FILE *s_log;
static Nfsu1Lock s_state;
static int  s_title_xvb = 1;          /* the title's last flip interval, in NTSC (Xbox) vblanks */
static volatile long long s_vblanks;  /* vblank handler calls */
static unsigned long long s_steps;
static long s_race_step = -1;         /* steps since the race started; -1 outside a race */
static long s_green_step = -1;        /* steps since the green light; -1 before it */
#define RACE_CLOCK_OWNER 0x00273868u  /* [[it]+0x14]: race clock, 0 until the green light (60 Hz study) */
static float s_dt_in, s_dt_used;
static int  s_vclock;                 /* the step clock (default on with the lock; NFSU1_STEP_CLOCK=0: off) */
#define FPS60_DT_BITS 0x3C88F9FCu     /* 0.01672076 s: x 1.0167 = 68/4000 s, the carry stays 0, 61 ticks a step */

static void init(void)
{
    const char *v;
    if (s_init)
        return;
    s_init = 1;
    nfsu1_lock_reset(&s_state);
    v = getenv("NFSU2_FPS60");
    s_lock = v && *v == '1' ? 61 : 30;
    if ((v = getenv("NFSU1_STEP_LOCK")) && *v) {
        s_lock = atoi(v) == 61 ? 61 : atoi(v) == 30 ? 30 : 0;
        s_forced = 1;
    }
    v = getenv("NFSU1_STEP_CLOCK");
    s_vclock = s_lock && !(v && *v == '0');
    v = getenv("RECOMP_VBLANK_HZ");
    s_mult = v && atoi(v) == 120 ? 2 : 1;
    fprintf(stderr, "[steplock] %s; step clock %s\n",
            s_lock == 30 ? "Xbox step lock: the title's flip interval in NTSC vblanks (race 1001/30000 s, 30 fps)"
            : s_lock == 61 ? "60 fps tweak: every step 61 ticks, flipped every vblank (changes the game)"
            : "off (NFSU1_STEP_LOCK=0): the title's wall-clock frame time",
            s_vclock ? "on" : "off");
    if ((v = getenv("NFSU1_STEP_LOG")) && *v) {
        s_log = fopen(v, "w");
        fprintf(stderr, s_log ? "[steplock] step log: %s\n" : "[steplock] cannot write %s\n", v);
    }
}

/* The 60 fps row, changed in the settings menu: taken only outside a race (the front end), so a race never changes its
 * step size half way. The timing state starts again, as at boot. A forced mode (NFSU1_STEP_LOCK) is left alone. */
static void adopt_mode(void)
{
    int want = nfsu1_fps60_want, lock;
    if (want < 0 || s_forced || !s_lock || s_race_step >= 0)
        return;
    lock = want ? 61 : 30;
    if (lock == s_lock)
        return;
    s_lock = lock;
    nfsu1_lock_reset(&s_state);
    fprintf(stderr, "[steplock] settings: %s from now on\n",
            lock == 61 ? "60 fps tweak (changes the game)" : "Xbox step lock, 30 fps in races");
}

int nfsu1_steplock_on(void)
{
    init();
    return s_lock;
}

void nfsu1_steplock_vblank(void)
{
    __atomic_add_fetch(&s_vblanks, 1, __ATOMIC_RELAXED);
}

static long long vblanks(void)
{
    return __atomic_load_n(&s_vblanks, __ATOMIC_RELAXED);
}

/* NTSC vblanks one step lasts: the title's flip interval, or 1 in the 60 fps mode. */
static int step_vblanks(void)
{
    return s_lock == 61 ? 1 : s_title_xvb;
}

/* Before the title's step: the frame time it is about to use. Returns what it should use instead. */
float nfsu1_steplock_dt(float measured)
{
    init();
    adopt_mode();
    s_dt_in = measured;
    s_dt_used = measured;
    if (s_lock && !G32(STEP_PLAYBACK)) {
        /* The title carries the rounding remainder of every step into the next. Entering a race it holds whatever
         * the front end left, which depends on how many menu steps ran, so the race's tick pattern would start in a
         * different phase each time. Start every race from zero, as a console that booted into it would. */
        if (s_race_step < 0 && G32(FLOW_STATE) == 6) {
            G32(STEP_CARRY) = 0;
            G32(STEP_ACC_60HZ) = 0;
        }
        nfsu1_lock_step(&s_state, vblanks(), step_vblanks() * s_mult);
        if (s_lock == 61) {
            uint32_t bits = FPS60_DT_BITS;
            memcpy(&s_dt_used, &bits, sizeof bits);
        } else
            s_dt_used = nfsu1_lock_dt(s_title_xvb);
    }
    return s_dt_used;
}

/* NFSU1_FLIP_STATS=1: per 600 Presents, how many vblanks and wall ms lay between them (in a race and out). */
static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

static void flip_stats(void)
{
    enum { N = 600 };
    static int on = -1, n;
    static long long last_vb = -1;
    static double last_ms, ms[N];
    static unsigned hist[6];
    struct timespec ts;
    double now;
    long long vb = vblanks();
    if (on < 0) { const char *v = getenv("NFSU1_FLIP_STATS"); on = v && *v == '1'; }
    if (!on)
        return;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    now = ts.tv_sec * 1e3 + ts.tv_nsec * 1e-6;
    if (last_vb >= 0) {
        long long d = vb - last_vb;
        hist[d < 0 ? 0 : d > 5 ? 5 : d]++;
        ms[n++] = now - last_ms;
    }
    last_vb = vb;
    last_ms = now;
    if (n == N) {
        qsort(ms, N, sizeof ms[0], cmp_double);
        fprintf(stderr, "[flips] %s: vblanks between Presents 0:%u 1:%u 2:%u 3:%u 4:%u 5+:%u; wall ms p50 %.2f p95 %.2f "
                "max %.2f\n", G32(FLOW_STATE) == 6 ? "race" : "front end", hist[0], hist[1], hist[2], hist[3], hist[4],
                hist[5], ms[N / 2], ms[N * 95 / 100], ms[N - 1]);
        n = 0;
        memset(hist, 0, sizeof hist);
    }
}

/* A Present with the title's interval field (1/2/3 = 1/2/4 vblanks). Returns the field to flip with. */
unsigned nfsu1_steplock_flip(unsigned field)
{
    int title = nfsu1_interval_vblanks((int)field);
    unsigned long late = s_state.late;
    long long dropped = s_state.dropped;
    int v;

    s_title_xvb = title;
    flip_stats();
    v = nfsu1_lock_flip(&s_state, vblanks(), step_vblanks() * s_mult);
    if (s_state.dropped != dropped)
        fprintf(stderr, "[steplock] %lld vblank(s) behind at step %llu: given up (total %lld)\n",
                s_state.dropped - dropped, s_steps, s_state.dropped);
    else if (s_state.late != late && (s_state.late & (s_state.late - 1)) == 0)
        fprintf(stderr, "[steplock] catching up: %u short flip(s) so far\n", s_state.late);
    return (unsigned)nfsu1_interval_field(v);
}

static pthread_t s_main;
static int s_main_set;
#define TSC_PER_VBLANK 12233333u         /* the runtime's counter is scaled to 733.33 MHz; x 1001/60000 s */
static uint32_t s_clock_reads;           /* this step's step-clock reads */
static uint32_t s_clock_steps;           /* vblanks of steps since the race's first read */

/* The step clock. Of the title's 61 reads of the time-stamp counter (sub_00123280, low 32 bits), these feed game state
 * in a race (each a return address in the caller): the effect-element seed (sub_00077310), and stamps and per-frame
 * deltas that drive timed blends and timers (sub_000FBD10, sub_00110FC0, sub_00111990, sub_00111FE0, sub_001142A0,
 * sub_001157E0, sub_001168D0). In a race, on the step thread, they read a counter that follows the steps: one locked
 * step of counts per step, plus the read's index among these within the step (so two reads never differ by 0). The
 * game then sees the same values in every run, so wall time cannot change a race. Every other read keeps the real
 * counter: the main loop's own frame time (the lock replaces it), profiling and statistics, reads whose value is
 * dropped, the streaming code (its reads come when I/O finishes, so counting them would shift the others), the
 * replay's spin-wait (sub_0002F0E0, which would spin for millions of reads on a counter that moves one per read),
 * other threads and the front end. The list and why: docs/research/step-lock-30.md, section 9. */
static int clock_follows_steps(uint32_t from)
{
    static const uint32_t sites[] = {
        0x0007733Cu,                          /* sub_00077310: element seed = rand(0xFFFF) + counter */
        0x000FBD40u, 0x000FBD61u,             /* sub_000FBD10: ms since the last frame, and its stamp */
        0x0011127Fu,                          /* sub_00110FC0: slot stamp */
        0x00111C07u,                          /* sub_00111990: timer reset stamp */
        0x00111FF3u, 0x0011200Bu,             /* sub_00111FE0: ms since the stamp into timed blends, new stamp */
        0x001142B6u,                          /* sub_001142A0: stamp */
        0x001157EBu, 0x00115803u,             /* sub_001157E0: ms since the last frame, and its stamp */
        0x00116A21u,                          /* sub_001168D0: start stamp of a timed item */
    };
    size_t i;
    for (i = 0; i < sizeof sites / sizeof sites[0]; i++)
        if (sites[i] == from)
            return 1;
    return 0;
}

uint32_t nfsu1_steplock_clock(uint32_t real, uint32_t from)
{
    static uint32_t base;
    static int in_race;
    if (!s_vclock || G32(FLOW_STATE) != 6 || !s_main_set || !pthread_equal(pthread_self(), s_main) ||
        !clock_follows_steps(from)) {
        if (G32(FLOW_STATE) != 6)
            in_race = 0;
        return real;
    }
    if (!in_race) {
        in_race = 1;
        base = real;
        s_clock_steps = 0;
    }
    return base + s_clock_steps * TSC_PER_VBLANK + s_clock_reads++;
}

/* ---- proof tools ---------------------------------------------------------------------------------------------- */

/* The player car's rigid body: [0x2C854C], set by sub_0012BF00 from the race manager [0x265AF4]. Found by watching
 * RAM (the camera sits on it); +0x60 position, +0x70 velocity (m/s), +0x80 angular velocity, +0x90 orientation rows.
 * Read only in a race. */
#define PLAYER_BODY 0x002C854Cu
static uint32_t player_car(void);
static int guest_ptr(uint32_t v);

static void memdump(void)
{
    static char dir[512];
    static long at[32];
    static int n = -1;
    int i;
    if (n < 0) {
        const char *v = getenv("NFSU1_MEMDUMP"), *c;
        n = 0;
        if (v && (c = strchr(v, ':')) && (size_t)(c - v) < sizeof dir) {
            memcpy(dir, v, (size_t)(c - v));
            for (c++; *c && n < 32; ) {
                char *e;
                at[n++] = strtol(c, &e, 10);
                c = *e == ',' ? e + 1 : e + strlen(e);
            }
        }
    }
    for (i = 0; i < n; i++)
        if (at[i] == s_race_step) {
            char path[600];
            FILE *f;
            snprintf(path, sizeof path, "%s/ram_%06ld.bin", dir, s_race_step);
            if ((f = fopen(path, "wb"))) {
                fwrite((uint8_t *)xbox_GetMemoryOffset() + 0x10000, 1, 64u * 1024 * 1024 - 0x10000, f);
                fclose(f);
                fprintf(stderr, "[steplock] RAM at race step %ld -> %s\n", s_race_step, path);
            }
            /* the physical mirror, where contiguous allocations live (0x80000000 + physical) */
            snprintf(path, sizeof path, "%s/phys_%06ld.bin", dir, s_race_step);
            if ((f = fopen(path, "wb"))) {
                fwrite((uint8_t *)xbox_GetMemoryOffset() + 0x80000000u, 1, 64u * 1024 * 1024, f);
                fclose(f);
            }
        }
}

static uint32_t race_clock(void)
{
    uint32_t o = G32(RACE_CLOCK_OWNER);
    return o ? G32(o + 0x14) : 0;
}

int nfsu1_steplock_seed(uint32_t *seed)
{
    const char *v = getenv("NFSU1_SEED");
    if (!v || !*v)
        return 0;
    *seed = (uint32_t)strtoul(v, NULL, 16);
    fprintf(stderr, "[steplock] random seed %08X (NFSU1_SEED)\n", *seed);
    return 1;
}

#define PROBE_MAX 256
#define DRAW_MAX 64
static uint32_t s_draw[DRAW_MAX];   /* this step's random draws (caller; top bit: another thread), NFSU1_PROBE */
static int s_ndraw;
void nfsu1_steplock_probe(int kind, uint32_t ret, uint32_t ret2)
{
    static struct { int kind, main; uint32_t ret, ret2; } seen[PROBE_MAX];
    static int n, on = -1;
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
    int i, main;
    if (on < 0) { const char *v = getenv("NFSU1_PROBE"); on = v && *v == '1'; }
    if (!on || s_green_step < 0 || !s_main_set)
        return;
    main = pthread_equal(pthread_self(), s_main);
    pthread_mutex_lock(&mu);
    if (kind == 1 && s_ndraw < DRAW_MAX)
        s_draw[s_ndraw++] = main ? ret2 : (ret2 | 0x80000000u);
    for (i = 0; i < n; i++)
        if (seen[i].kind == kind && seen[i].ret == ret && seen[i].ret2 == ret2 && seen[i].main == main)
            break;
    if (i == n && n < PROBE_MAX) {
        seen[n].kind = kind; seen[n].ret = ret; seen[n].ret2 = ret2; seen[n].main = main; n++;
        fprintf(stderr, "[probe] %s from %08x/%08x %s thread, first at green step %ld\n",
                kind == 1 ? "random draw" : "clock read", ret, ret2, main ? "step" : "OTHER", s_green_step);
    }
    pthread_mutex_unlock(&mu);
}

long nfsu1_steplock_race_step(void)
{
    return s_race_step;
}

unsigned long long nfsu1_steplock_steps(void)
{
    return s_steps;
}

static void stall(void)
{
    static long at = -2, ms;
    if (at == -2) {
        const char *v = getenv("NFSU1_STALL");
        at = -1;
        if (v && sscanf(v, "%ld:%ld", &at, &ms) != 2) at = -1;
    }
    if (at >= 0 && s_green_step == at) {
        fprintf(stderr, "[steplock] stall %ld ms after green step %ld\n", ms, at);
        usleep((useconds_t)(ms * 1000));
    }
}

/* ---- pictures at race steps, freeze and tweak (tests only) ----------------------------------------------------- */

/* The renderer's picture request and draw controls (mtl_renderer.h), the executor's frame replay (nv2a_backend.h);
 * nothing without a renderer that has them. */
__attribute__((weak)) void nv2a_mtl_shot(const char *stem) { (void)stem; }
__attribute__((weak)) void nv2a_mtl_debug_ctl(const char *text) { (void)text; }
extern void nv2a_pb_freeze_record(int on);
extern void nv2a_pb_freeze_hold(int on);

static void shots(void)
{
    static char stem[480];
    static long at[64];
    static int n = -1;
    if (n < 0) {
        const char *v = getenv("NFSU1_SHOTS"), *c;
        n = 0;
        if (v && (c = strchr(v, ':')) && (size_t)(c - v) < sizeof stem) {
            memcpy(stem, v, (size_t)(c - v));
            for (c++; *c && n < 64; ) {
                char *e;
                at[n++] = strtol(c, &e, 10);
                c = *e == ',' ? e + 1 : e + strlen(e);
            }
        }
    }
    for (int i = 0; i < n; i++)
        if (at[i] == s_race_step) {
            char path[512];
            snprintf(path, sizeof path, "%s_r%05ld", stem, s_race_step);
            nv2a_mtl_shot(path);
        }
}

/* The control file, read again when it changes: its draw controls go to the renderer; poke, shot, step and run act
 * once per change. Returns 1 for step, 2 for run, else 0. */
static int ctl_poll(void)
{
    static const char *path;
    static struct timespec seen;
    static int init_done;
    struct stat st;
    char *text, *line;
    FILE *f;
    long n;
    int act = 0;

    if (!init_done) {
        init_done = 1;
        path = getenv("NFSU1_DEBUG_CTL");
    }
    if (!path || !*path || stat(path, &st) != 0
        || (st.st_mtimespec.tv_sec == seen.tv_sec && st.st_mtimespec.tv_nsec == seen.tv_nsec))
        return 0;
    seen = st.st_mtimespec;
    if (!(f = fopen(path, "rb")))
        return 0;
    text = malloc(65537);
    n = text ? (long)fread(text, 1, 65536, f) : 0;
    fclose(f);
    if (!text)
        return 0;
    text[n] = 0;
    nv2a_mtl_debug_ctl(text);
    for (line = text; line && *line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL) {
        unsigned addr;
        char arg[512];
        if (sscanf(line, "poke=%x:%511[^ \t\r\n]", &addr, arg) == 2) {
            for (size_t k = 0; arg[k] && arg[k + 1]; k += 2) {
                unsigned b;
                if (sscanf(arg + k, "%2x", &b) != 1)
                    break;                              /* the bytes end at the first non-hex pair */
                *((volatile uint8_t *)xbox_GetMemoryOffset() + addr + k / 2) = (uint8_t)b;
            }
            fprintf(stderr, "[freeze] poke %08X: %s\n", addr, arg);
        } else if (sscanf(line, "shot=%511[^\n]", arg) == 1) {
            nv2a_mtl_shot(arg);
        } else if (!strncmp(line, "step=1", 6)) {
            act = 1;
        } else if (!strncmp(line, "run=1", 5)) {
            act = 2;
        }
    }
    free(text);
    fprintf(stderr, "[freeze] control file read (race step %ld)\n", s_race_step);
    return act;
}

/* NFSU1_FREEZE=<r>: hold the game before the step after race step r, so the picture is that of NFSU1_SHOTS's r,
 * and let the executor redraw it until the control file says step=1 (one more step, then hold) or run=1. */
static void freeze(void)
{
    static long at = -2;
    if (at == -2) {
        const char *v = getenv("NFSU1_FREEZE");
        at = v && *v ? strtol(v, NULL, 10) : -1;
        if (at >= 0)
            nv2a_pb_freeze_record(1);
    }
    if (at < 0 || s_race_step != at + 1) {
        ctl_poll();
        return;
    }
    fprintf(stderr, "[freeze] held after race step %ld\n", at);
    nv2a_pb_freeze_hold(1);
    for (;;) {
        int act = ctl_poll();
        if (act) {
            at = act == 1 ? s_race_step : -1;
            break;
        }
        usleep(20000);
    }
    nv2a_pb_freeze_hold(0);
    fprintf(stderr, "[freeze] %s\n", at >= 0 ? "one step" : "running");
}

/* After the title's step. Lines are written for the state the previous loop iteration left (the car moves later in
 * the loop), tagged with this step's numbers. */
void nfsu1_steplock_after_step(void)
{
    uint32_t car;
    struct timespec ts;

    init();
    if (!s_main_set) { s_main = pthread_self(); s_main_set = 1; }
    s_steps++;
    s_clock_reads = 0;
    s_clock_steps += (uint32_t)step_vblanks();
    if (G32(FLOW_STATE) == 6)
        s_race_step++;
    else
        s_race_step = -1;
    if (s_race_step >= 0 && race_clock() != 0)
        s_green_step++;
    else
        s_green_step = -1;
    if (s_race_step >= 0) {
        memdump();
        shots();
        stall();
        freeze();
        nfsu1_overlay_test_step(s_race_step);
    }
    if (!s_log)
        return;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    fprintf(s_log, "%llu f%u r%ld g%ld rc=%u in=%.6f used=%08x ticks=%u step=%08x clk=%u c60=%u rng=%08x",
            s_steps, G32(FLOW_STATE), s_race_step, s_green_step, s_race_step >= 0 ? race_clock() : 0, s_dt_in, *(uint32_t *)&s_dt_used, G32(STEP_TICKS),
            G32(STEP_SECONDS), G32(GAME_CLOCK), G32(CLOCK_60HZ), G32(0x002503E8u));
    if ((car = player_car()) != 0) {
        float vx = GF(car + 0x70), vy = GF(car + 0x74), vz = GF(car + 0x78);
        fprintf(s_log, " pos=%08x,%08x,%08x vel=%08x,%08x,%08x ang=%08x,%08x,%08x rot=%08x,%08x,%08x"
                " (%.3f %.3f %.3f, %.3f m/s)",
                G32(car + 0x60), G32(car + 0x64), G32(car + 0x68), G32(car + 0x70), G32(car + 0x74), G32(car + 0x78),
                G32(car + 0x80), G32(car + 0x84), G32(car + 0x88), G32(car + 0x90), G32(car + 0x94), G32(car + 0x98),
                GF(car + 0x60), GF(car + 0x64), GF(car + 0x68), sqrtf(vx * vx + vy * vy + vz * vz));
    }
    if ((car = player_car()) != 0) {
        /* every racer: the bodies are linked through +0 in race order (60 Hz study); by address for a stable order */
        uint32_t cars[8], c;
        int n = 0, i, j;
        for (c = car; guest_ptr(c) && n < 8; c = G32(c)) {
            for (i = 0; i < n && cars[i] != c; i++) {}
            if (i < n)
                break;
            for (j = n++; j > 0 && cars[j - 1] > c; j--)
                cars[j] = cars[j - 1];
            cars[j] = c;
        }
        fprintf(s_log, " cars=%d", n);
        for (i = 0; i < n; i++)
            fprintf(s_log, " c%d=%08x,%08x,%08x,%08x,%08x,%08x", i, G32(cars[i] + 0x60), G32(cars[i] + 0x64),
                    G32(cars[i] + 0x68), G32(cars[i] + 0x70), G32(cars[i] + 0x74), G32(cars[i] + 0x78));
    }
    if (s_ndraw) {
        int i;
        fprintf(s_log, " dr=");
        for (i = 0; i < s_ndraw; i++)
            fprintf(s_log, "%s%x", i ? "," : "", s_draw[i]);
        s_ndraw = 0;
    }
    fprintf(s_log, " | vb=%lld wall=%.6f late=%u dropped=%lld\n", vblanks(),
            ts.tv_sec + ts.tv_nsec * 1e-9, s_state.late, s_state.dropped);
    if ((s_steps & 63) == 0)
        fflush(s_log);
}

static int guest_ptr(uint32_t v)
{
    return (v >= 0x10000u && v < 0x04000000u) || (v >= 0x80000000u && v < 0x84000000u);
}

static uint32_t player_car(void)
{
    return s_race_step >= 0 ? G32(PLAYER_BODY) : 0;
}

/* ---- pad input by race step ----------------------------------------------------------------------------------- */

#define PAD_STEPS_MAX 64
typedef struct { long at, hold; uint8_t digital, analog; } PadStep;
static PadStep s_pad[PAD_STEPS_MAX];
static int s_pad_n = -1;

static void pad_parse(void)
{
    static const struct { const char *name; uint8_t digital, analog; } names[] = {
        { "up", 0x01, 0 }, { "down", 0x02, 0 }, { "left", 0x04, 0 }, { "right", 0x08, 0 },
        { "start", 0x10, 0 }, { "back", 0x20, 0 }, { "lthumb", 0x40, 0 }, { "rthumb", 0x80, 0 },
        { "a", 0, 0x01 }, { "b", 0, 0x02 }, { "x", 0, 0x04 }, { "y", 0, 0x08 },
        { "black", 0, 0x10 }, { "white", 0, 0x20 }, { "lt", 0, 0x40 }, { "rt", 0, 0x80 },
    };
    const char *p = getenv("NFSU1_PAD_STEPS");
    s_pad_n = 0;
    while (p && *p && s_pad_n < PAD_STEPS_MAX) {
        PadStep *s = &s_pad[s_pad_n];
        char *end;
        size_t k, len;
        s->at = strtol(p, &end, 10);
        s->digital = s->analog = 0;
        if (*end != ':')
            break;
        for (p = end + 1; *p && *p != ':'; p += *p == '+') {
            len = strcspn(p, "+:");
            for (k = 0; k < sizeof names / sizeof names[0]; k++)
                if (strlen(names[k].name) == len && !strncmp(names[k].name, p, len)) {
                    s->digital |= names[k].digital;
                    s->analog |= names[k].analog;
                }
            p += len;
        }
        if (*p != ':')
            break;
        s->hold = strtol(p + 1, &end, 10);
        s_pad_n++;
        p = *end == ',' ? end + 1 : end + strlen(end);
    }
    if (s_pad_n)
        fprintf(stderr, "[steplock] pad script by race step: %d entries\n", s_pad_n);
}

/* ---- pad record and replay (NFSU1_PAD_RECORD / NFSU1_PAD_REPLAY) ------------------------------------------------- */

typedef struct { unsigned long long step; long race; uint8_t pad[18]; } PadRec;
static FILE *s_rec;
static int s_rec_on = -1;
static uint8_t s_rec_last[18];
static PadRec *s_play;
static size_t s_play_n, s_play_menu, s_play_race;
static uint8_t s_play_held[18];
static int s_play_on = -1;

static void pad_record(const uint8_t *x)
{
    if (s_rec_on < 0) {
        const char *f = getenv("NFSU1_PAD_RECORD");
        s_rec = f && *f ? fopen(f, "w") : NULL;
        s_rec_on = s_rec != NULL;
        if (s_rec_on) {
            memset(s_rec_last, 0xFF, sizeof s_rec_last);
            fprintf(stderr, "[steplock] recording pad 1 to %s\n", f);
        }
    }
    if (!s_rec_on || !memcmp(x, s_rec_last, 18))
        return;
    memcpy(s_rec_last, x, 18);
    fprintf(s_rec, "%llu %ld ", s_steps, s_race_step);
    for (int i = 0; i < 18; i++)
        fprintf(s_rec, "%02x", x[i]);
    fputc('\n', s_rec);
    fflush(s_rec);
}

static void pad_replay_load(void)
{
    const char *f = getenv("NFSU1_PAD_REPLAY");
    FILE *in = f && *f ? fopen(f, "r") : NULL;
    char line[256];
    size_t cap = 0, lineno = 0;
    int cut = 0;
    s_play_on = 0;
    if (!in)
        return;
    /* A replay is worth something only while it is the recording: a bad row (skipped, it would apply the next change
     * early), a line longer than a row, a read error or no memory turns the whole replay off and says so. A last row
     * with no line end (a recording cut off mid-write) is left out even when it parses. */
    while (fgets(line, sizeof line, in)) {
        PadRec e;
        size_t len = strlen(line);
        int whole = len && line[len - 1] == '\n';
        lineno++;
        if (!whole && !feof(in)) {
            fprintf(stderr, "[steplock] pad replay %s: line %zu is too long; replay off\n", f, lineno);
            s_play_n = 0;
            break;
        }
        if (line[strspn(line, " \t\r\n")] == '\0')
            continue;                               /* blank */
        if (!whole) {
            cut = 1;
            break;
        }
        if (!nfsu1_pad_row(line, &e.step, &e.race, e.pad)) {
            fprintf(stderr, "[steplock] pad replay %s: line %zu is not a pad row; replay off\n", f, lineno);
            s_play_n = 0;
            break;
        }
        if (s_play_n == cap) {                      /* doubling; the old table kept if the system says no */
            size_t want = cap ? 2 * cap : 1024;
            PadRec *grown = want <= SIZE_MAX / sizeof *s_play ? realloc(s_play, want * sizeof *s_play) : NULL;
            if (!grown) {
                fprintf(stderr, "[steplock] pad replay: out of memory after %zu changes; replay off\n", s_play_n);
                s_play_n = 0;
                break;
            }
            s_play = grown;
            cap = want;
        }
        s_play[s_play_n++] = e;
    }
    if (ferror(in)) {
        fprintf(stderr, "[steplock] pad replay %s: read error; replay off\n", f);
        s_play_n = 0;
    }
    fclose(in);
    if (!s_play_n) {
        free(s_play);
        s_play = NULL;
    }
    s_play_on = s_play_n > 0;
    fprintf(stderr, "[steplock] replaying %zu pad changes from %s%s\n", s_play_n, f,
            cut && s_play_n ? " (a cut-off last row left out)" : "");
}

/* The pad as it was at this point of the recording: in a race the last change at or before this race step, outside a
 * race the last change at or before this game step (menus). Returns 0 when the recording has nothing yet. */
static int pad_replay(uint8_t *x)
{
    size_t *at = s_race_step >= 0 ? &s_play_race : &s_play_menu;
    const PadRec *hit = NULL;
    if (s_play_on < 0)
        pad_replay_load();
    if (!s_play_on)
        return 0;
    while (*at < s_play_n) {
        const PadRec *e = &s_play[*at];
        int race = e->race >= 0;
        if (race != (s_race_step >= 0)) {            /* skip the other phase's lines */
            if (race && s_race_step < 0)
                break;                              /* the race part waits for the race */
            (*at)++;
            continue;
        }
        if (race ? e->race > s_race_step : e->step > s_steps)
            break;
        hit = e;
        (*at)++;
    }
    if (hit)
        memcpy(s_play_held, hit->pad, 18);          /* the held state, reused until the next change */
    else if (*at == 0)
        return 0;
    memcpy(x, s_play_held, 18);
    return 1;
}

/* After the title's XInputGetState (sub_001ED1F7), on the game's own thread once per loop: in a race the script is
 * the pad's only input, buttons and sticks, keyed by the green step. Applied here and not in the USB report (which the
 * emulated controller builds on its own clock) so that a press always lands on the same step: the report path let a
 * press reach the game a step early or late (found by the NFSU1 60 Hz study). XINPUT_STATE: +0 packet number,
 * +4 buttons (word), +6 eight analog buttons, +14 four sticks (short). */
void nfsu1_steplock_pad_state(uint32_t state)
{
    static uint32_t packet;
    long r = s_green_step;
    uint8_t *x;
    int i, b;
    if (s_pad_n < 0)
        pad_parse();
    if (!state)
        return;
    x = (uint8_t *)xbox_GetMemoryOffset() + state;
    pad_record(x + 4);
    if (pad_replay(x + 4)) {
        G32(state) = 0x40000000u + ++packet;
        return;
    }
    if (s_race_step < 0 || !s_pad_n)
        return;
    memset(x + 4, 0, 18);
    for (i = 0; r >= 0 && i < s_pad_n; i++)
        if (r >= s_pad[i].at && r < s_pad[i].at + s_pad[i].hold) {
            x[4] |= s_pad[i].digital;
            for (b = 0; b < 8; b++)
                if (s_pad[i].analog & (1u << b))
                    x[6 + b] = 0xFF;
        }
    /* a new packet every read, so the title never skips one as unchanged */
    G32(state) = 0x40000000u + ++packet;
}

