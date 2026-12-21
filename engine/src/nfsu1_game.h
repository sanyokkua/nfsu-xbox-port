/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 sanyokkua and contributors. MIT License (see LICENSES/MIT.txt).
 *
 * What the NFS Underground game files (nfsu1_*.c) share with each other and with the host:
 *   nfsu1_main.c          boot of the guest
 *   nfsu1_hooks.c         overrides of lifted functions (the one file regen.sh scans)
 *   nfsu1_options_game.c  Options > Camera rows, nfsu1x_options.txt, the overlay's get/set
 *   nfsu1_host.c          host-thread helpers: save search, timer watchdog, R3
 *   nfsu1_steplock.c      the opt-in step lock and its proof tools (step log, pad by race step) */
#ifndef NFSU1_GAME_H
#define NFSU1_GAME_H

#include <stddef.h>
#include <stdint.h>

/* ---- boot (nfsu1_main.c) ---- */
int  nfsu2_game_main(void);              /* called by mac_main.c on the game thread */

/* ---- options (nfsu1_options_game.c) ---- */
void nfsu1_options_load(void);           /* once at boot */
int  nfsu1_option_get(int which);        /* the overlay: 0 reflections, 1 scale, 2 AA, 3 aniso, 4 square */
void nfsu1_option_set(int which, int choice);
const char *nfsu1_row_label(int row);
const char *nfsu1_row_text(int row);     /* text of the current choice */
void nfsu1_row_step(int row, int dir);   /* dir +1 / -1, wraps; applies, saves, logs */
int  nfsu1_reflections_on(void);

/* ---- host helpers (nfsu1_host.c) ---- */
const char *nfsu1_game_dir(void);        /* NFSU2_GAME_DIR, else "game" */
int  nfsu1_newest_save(char *stem, size_t cap);   /* saves on disk; stem of the newest */
void nfsu1_host_init(void);              /* timer watchdog, R3 hook */
void overlay_host_pause(int paused);     /* the settings menu opens (1) or closes (0): the overlay's render thread */
void nfsu1_pause_pad_state(uint32_t state);   /* after XInputGetState: the menu's Start press, while driving */
void nfsu1_overlay_test_step(long race_step); /* NFSU1_PAUSE_TEST (overlay/nfsu1_pad.cpp): after each game step */

/* ---- step lock (nfsu1_steplock.c) ---- */
int      nfsu1_steplock_on(void);           /* NFSU1_STEP_LOCK=30 */
void     nfsu1_steplock_vblank(void);       /* from the vblank handler */
float    nfsu1_steplock_dt(float measured); /* before the title's step: the frame time to use */
void     nfsu1_steplock_after_step(void);   /* after it: counters, step log */
unsigned nfsu1_steplock_flip(unsigned field);   /* a Present's interval field -> the field to flip with */
void     nfsu1_steplock_pad_state(uint32_t state);   /* NFSU1_PAD_STEPS: after XInputGetState, its XINPUT_STATE */
uint32_t nfsu1_steplock_clock(uint32_t real, uint32_t from);   /* the step clock: a counter read's value */
int      nfsu1_steplock_seed(uint32_t *seed);  /* NFSU1_SEED=<hex>: 1 and the seed when set */  /* NFSU1_STEP_CLOCK: the title's counter read */
long     nfsu1_steplock_race_step(void);   /* steps since the race started; -1 outside a race */
unsigned long long nfsu1_steplock_steps(void);   /* game steps so far */
void     nfsu1_steplock_probe(int kind, uint32_t ret, uint32_t ret2);  /* NFSU1_PROBE: 1 random draw, 2 clock read */

/* ---- decisions without runtime or guest (nfsu1_logic.c) ---- */
int   nfsu1_scan_saves(const char *title_dir, char *stem, size_t cap);
float nfsu1_hud_shift(float centre, float aspect);
/* Detail distance: the factor (1 = the original, 2, 4, 6, 8; anything else reads as 1) and the scaled on-screen size the
 * game's model choice sees. */
float nfsu1_detail_factor(const char *value);
int nfsu1_detail_size(int size, float factor);

/* Step lock (NFSU1_STEP_LOCK=30): every game step is the Xbox's frame time, and pictures are paced so that game time
 * keeps up with the display's vblanks. Counts are host vblanks. */
typedef struct {
    long long due;          /* vblank at which the newest step's picture is due; -1 before the first step */
    long long dropped;      /* vblanks given up: frames too late to catch up (loads, long stalls) */
    unsigned  late;         /* flips sent after 1 vblank instead of the title's interval, to catch up */
} Nfsu1Lock;
int   nfsu1_interval_vblanks(int field);    /* D3D flip interval field 1/2/3 -> 1/2/4 vblanks; anything else 1 */
int   nfsu1_interval_field(int vblanks);    /* 1/2/4 -> 1/2/3 */
float nfsu1_lock_dt(int xbox_vblanks);      /* the step's frame time: xbox_vblanks NTSC vblanks (1001/60000 s each) */
void  nfsu1_lock_reset(Nfsu1Lock *s);
void  nfsu1_lock_step(Nfsu1Lock *s, long long now, int vblanks);    /* a step of `vblanks` begins at vblank `now` */
int   nfsu1_lock_flip(Nfsu1Lock *s, long long now, int title_vblanks); /* vblanks to wait for this step's flip */

/* Overlay pause: when the settings menu opens while the player drives, the title gets one Start press, so it shows its
 * own pause menu. One call per title pad read (once per game step). gen: how many times the menu has opened; open: it
 * is open now; driving: a race whose clock runs; paused: the title's pause is on. Returns the buttons to add to the
 * read (0x10 Start, or 0); *event says what happened, for the log. */
enum { NFSU1_PAUSE_PRESS_READS = 3, NFSU1_PAUSE_CONFIRM_READS = 30 };
enum { NFSU1_PEV_NONE, NFSU1_PEV_PRESSED, NFSU1_PEV_SKIPPED, NFSU1_PEV_CONFIRMED, NFSU1_PEV_NOT_CONFIRMED };
typedef struct {
    unsigned gen_done;      /* the last open already decided */
    int phase;              /* 0 idle, 1 pressing Start, 2 waiting for the title's pause */
    int reads;              /* reads in this phase */
} Nfsu1Pause;
unsigned nfsu1_pause_read(Nfsu1Pause *s, unsigned gen, int open, int driving, int paused, int *event);

/* One row of a pad recording (NFSU1_PAD_RECORD): "<game step> <race step> <36 hex digits>" (the 18 bytes of
 * XINPUT_GAMEPAD), blanks between, an optional line end. 1 with the fields filled; 0, nothing written, for anything
 * else (a cut or garbled row, a sign or 0x in the hex, a number out of range). */
int nfsu1_pad_row(const char *line, unsigned long long *step, long *race, uint8_t pad[18]);

enum { NFSU1_TIMER_ENTRIES = 63, NFSU1_TIMER_SIZE = 0x44 };
typedef struct {
    void *ctx;
    uint8_t  (*rd8)(void *ctx, uint32_t va);
    uint16_t (*rd16)(void *ctx, uint32_t va);
    uint32_t (*rd32)(void *ctx, uint32_t va);
    void (*wr32)(void *ctx, uint32_t va, uint32_t value);
    unsigned long long (*now)(void *ctx);                                     /* interrupt time, 100 ns */
    int  (*timer_state)(void *ctx, uint32_t va, long long *due_ms, int *signaled);   /* 1 armed, 0 not, -1 no event */
    void (*timer_fire)(void *ctx, uint32_t va);
} Nfsu1WatchEnv;
/* One pass; seen[] is the watchdog's memory (id + 1 of an entry that looked lost). Returns how many it fired. */
int nfsu1_watch_pass(const Nfsu1WatchEnv *env, uint32_t table, uint32_t seen[NFSU1_TIMER_ENTRIES], unsigned *logged);

/* Rows added to Options > Camera: reflections only without a video renderer. */
#if defined(NFSU2_METAL)
#define NFSU1_ROWS 5
#else
#define NFSU1_ROWS 1
#endif

#endif
