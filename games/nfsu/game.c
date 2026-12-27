/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 sanyokkua and contributors. MIT License (see LICENSES/MIT.txt).
 *
 * game.c -- NFS Underground (Xbox, USA): identity and boot (the boot itself is engine/src/common/boot.c). */
#include "common/boot.h"
#include "common/game_api.h"
#include "nfsu.h"
#include "apu/apu.h"

const char *game_title(void) { return "NFS Underground"; }
const char *game_log_name(void) { return "nfsu1"; }     /* logs/nfsu1.log, as in every version */

/* The sticks pass as they are: the game has its own dead zone and range. */
int game_stick_range(void) { return 0; }

static void game_init(void)
{
    nfsu1_options_load();
    nfsu1_host_init();
}

int game_main(void)
{
    /* Three mono voices of the intro and attract movies go to the LFE bus alone; the engine drops it unless told. Before the
     * boot: recomp_boot starts the APU before it calls game_init. -3 dB to both sides (docs/PORTING-nfsu.md, "LFE"). */
    mcpx_apu_set_lfe_gain(0.70710678f);
    return recomp_boot("Need for Speed: Underground (Xbox)", game_init);
}
