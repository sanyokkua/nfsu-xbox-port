/* Copyright (c) 2026 sanyokkua and contributors. MIT License (see LICENSES/MIT.txt).
 *
 * Step lock and its proof tools. All off unless their variable is set; with none set the game runs as before.
 *
 *   NFSU1_STEP_LOCK=30     every game step gets the Xbox's frame time (the title's flip interval in NTSC vblanks:
 *                          2 in a race = 1001/30000 s, 1 in the front end), and flips are paced to the vblanks
 *                          the steps owe (nfsu1_lock_flip). The title's own arithmetic in sub_001410D0 then turns
 *                          that into ticks exactly as on a console that never misses a frame.
 *   NFSU1_STEP_LOG=<file>  one line per game step: step index, flow, race step, the frame time the title got, its
 *                          ticks, step and clocks, the player car; after '|' the parts that depend on the host
 *                          (vblank count, wall time). Compare runs with: cut -d'|' -f1
 *   NFSU1_PAD_STEPS=<script>  pad 1 input by race step instead of wall time: "step:buttons:steps,...", steps
 *                          counted from the green light (the first step whose race clock is running), buttons as
 *                          RECOMP_PAD_SCRIPT's. In a race it replaces pad 1's buttons, nothing pressed before the
 *                          green light (a wall-timed script still drives the menus).
 *   NFSU1_SEED=<hex>       (proof tool) the race's random numbers seeded with this instead of the wall clock.
 *   NFSU1_STEP_CLOCK=1     (with the lock; experimental proof tool) in a race the title's counter read
 *                          (sub_00123280) on the step thread returns a clock that advances by the locked step at
 *                          each step, plus one count per read in the step, instead of the wall clock.
 *   NFSU1_PROBE=1          print each code address that draws the race's random numbers or reads the clock in a race
 *                          (first time, with the green step and whether it is the step's thread); log rng= per step.
 *   NFSU1_STALL=<g>:<ms>   sleep that long after green step g (a deterministic host hitch, for proofs).
 *   NFSU1_MEMDUMP=<dir>:<step>,<step>...  guest RAM at those race steps, for finding state (diagnostic).
 *
 * The hooks (nfsu1_hooks.c) call in from the game thread (step, flip) and the vblank handler (count). */
#include "nfsu1_game.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>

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

static int  s_init, s_lock, s_mult = 1;
static FILE *s_log;
static Nfsu1Lock s_state;
static int  s_title_xvb = 1;          /* the title's last flip interval, in NTSC (Xbox) vblanks */
static volatile long long s_vblanks;  /* vblank handler calls */
static unsigned long long s_steps;
static long s_race_step = -1;         /* steps since the race started; -1 outside a race */
static long s_green_step = -1;        /* steps since the green light; -1 before it */
#define RACE_CLOCK_OWNER 0x00273868u  /* [[it]+0x14]: race clock, 0 until the green light (60 Hz study) */
static float s_dt_in, s_dt_used;
static int  s_vclock;                 /* NFSU1_STEP_CLOCK */
static uint32_t s_vnow;               /* the virtual counter while a race runs */
static double s_vfrac;

static void init(void)
{
    const char *v;
    if (s_init)
        return;
    s_init = 1;
    nfsu1_lock_reset(&s_state);
    v = getenv("NFSU1_STEP_LOCK");
    s_lock = v && atoi(v) == 30;
    v = getenv("NFSU1_STEP_CLOCK");
    s_vclock = s_lock && v && *v == '1';
    if (s_vclock)
        fprintf(stderr, "[steplock] step clock: races read a counter driven by the steps\n");
    v = getenv("RECOMP_VBLANK_HZ");
    s_mult = v && atoi(v) == 120 ? 2 : 1;
    if (s_lock)
        fprintf(stderr, "[steplock] on: steps of the title's flip interval in NTSC vblanks (race 1001/30000 s)\n");
    if ((v = getenv("NFSU1_STEP_LOG")) && *v) {
        s_log = fopen(v, "w");
        fprintf(stderr, s_log ? "[steplock] step log: %s\n" : "[steplock] cannot write %s\n", v);
    }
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

/* Before the title's step: the frame time it is about to use. Returns what it should use instead. */
float nfsu1_steplock_dt(float measured)
{
    init();
    s_dt_in = measured;
    s_dt_used = measured;
    if (s_lock && !G32(STEP_PLAYBACK)) {
        /* The title carries the rounding remainder of every step into the next. Entering a race it holds whatever
         * the front end left, which depends on how many menu steps ran, so the race's tick pattern would start in a
         * different phase each time. Start every race from zero, as a console that booted into it would. */
        if (s_race_step < 0 && G32(FLOW_STATE) == 6) {
            G32(STEP_CARRY) = 0;
            G32(STEP_ACC_60HZ) = 0;
            s_vfrac = 0;
        }
        if (s_vclock && G32(FLOW_STATE) == 6) {
            /* counter ticks per ms: the title's calibration [0x2C66B0] is ms per tick */
            double ms_per_tick = GF(0x002C66B0u), t;
            if (ms_per_tick > 0) {
                t = nfsu1_lock_dt(s_title_xvb) * 1000.0 / ms_per_tick + s_vfrac;
                s_vnow += (uint32_t)t;
                s_vfrac = t - (uint32_t)t;
            }
        }
        nfsu1_lock_step(&s_state, vblanks(), s_title_xvb * s_mult);
        s_dt_used = nfsu1_lock_dt(s_title_xvb);
    }
    return s_dt_used;
}

/* A Present with the title's interval field (1/2/3 = 1/2/4 vblanks). Returns the field to flip with. */
unsigned nfsu1_steplock_flip(unsigned field)
{
    int title = nfsu1_interval_vblanks((int)field);
    unsigned long late = s_state.late;
    long long dropped = s_state.dropped;
    int v;

    s_title_xvb = title;
    v = nfsu1_lock_flip(&s_state, vblanks(), title * s_mult);
    if (s_state.dropped != dropped)
        fprintf(stderr, "[steplock] %lld vblank(s) behind at step %llu: given up (total %lld)\n",
                s_state.dropped - dropped, s_steps, s_state.dropped);
    else if (s_state.late != late && (s_state.late & (s_state.late - 1)) == 0)
        fprintf(stderr, "[steplock] catching up: %u short flip(s) so far\n", s_state.late);
    return (unsigned)nfsu1_interval_field(v);
}

static pthread_t s_main;
static int s_main_set;
#define TSC_PER_STEP 24466667u           /* 733333333 x 1001/30000 */
static uint32_t s_clock_reads;           /* this step's reads on the step thread */

/* NFSU1_STEP_CLOCK: in a race the step thread's reads of the time-stamp counter (low 32 bits, 733.33 MHz) come from
 * the step count: one locked step (1001/30000 s) of counts per step, plus the read's index within the step so that
 * waits still end. Code that mixes the clock into its state (sub_00077310 seeds effect elements with it) then sees
 * the same values in every run. Other threads keep the real counter. */
uint32_t nfsu1_steplock_clock(uint32_t real)
{
    static uint32_t base;
    static int in_race;
    if (!s_vclock || G32(FLOW_STATE) != 6 || !s_main_set || !pthread_equal(pthread_self(), s_main)) {
        if (G32(FLOW_STATE) != 6)
            in_race = 0;
        return real;
    }
    if (!in_race) {
        in_race = 1;
        base = real - (uint32_t)s_steps * TSC_PER_STEP;
    }
    return base + (uint32_t)s_steps * TSC_PER_STEP + s_clock_reads++;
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
        stall();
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
    if (s_race_step < 0 || !s_pad_n || !state)
        return;
    x = (uint8_t *)xbox_GetMemoryOffset() + state;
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

