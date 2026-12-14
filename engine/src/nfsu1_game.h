/* Copyright (c) 2026 sanyokkua and contributors. MIT License (see LICENSES/MIT.txt).
 *
 * What the NFS Underground game files (nfsu1_*.c) share with each other and with the host:
 *   nfsu1_main.c          boot of the guest
 *   nfsu1_hooks.c         overrides of lifted functions (the one file regen.sh scans)
 *   nfsu1_options_game.c  Options > Camera rows, nfsu1x_options.txt, the overlay's get/set
 *   nfsu1_host.c          host-thread helpers: save search, timer watchdog, R3 */
#ifndef NFSU1_GAME_H
#define NFSU1_GAME_H

#include <stddef.h>
#include <stdint.h>

/* ---- boot (nfsu1_main.c) ---- */
int  nfsu2_game_main(void);              /* called by apple_main.c on the game thread */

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

/* ---- decisions without runtime or guest (nfsu1_logic.c) ---- */
int   nfsu1_scan_saves(const char *title_dir, char *stem, size_t cap);
float nfsu1_hud_shift(float centre);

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
#if defined(NFSU2_METAL) || defined(NFSU2_VULKAN)
#define NFSU1_ROWS 5
#else
#define NFSU1_ROWS 1
#endif

#endif
