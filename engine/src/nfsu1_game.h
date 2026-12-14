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
int  nfsu1_row_count(void);              /* rows added to the game's Camera screen */
const char *nfsu1_row_label(int row);
const char *nfsu1_row_text(int row);     /* text of the current choice */
void nfsu1_row_step(int row, int dir);   /* dir +1 / -1, wraps; applies, saves, logs */
int  nfsu1_reflections_on(void);

/* ---- host helpers (nfsu1_host.c) ---- */
const char *nfsu1_game_dir(void);        /* NFSU2_GAME_DIR, else "game" */
int  nfsu1_newest_save(const char *game_dir, char *stem, size_t cap);   /* count; stem of the newest */
void nfsu1_host_init(void);              /* timer watchdog, R3 hook */

#endif
