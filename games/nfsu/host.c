/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 sanyokkua and contributors. MIT License (see LICENSES/MIT.txt).
 *
 * Helpers that run on host threads and never execute guest code: the save search for NFSU1_AUTOLOAD, the thread
 * for the timer watchdog (the decision is in logic.c), the optional R3 = next song button (on the game thread), and the settings
 * menu's pause (overlay_host_pause; the decision is in logic.c). They read and write guest memory directly, in
 * single aligned words or bytes. */
#include "nfsu.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include <xbox/xboxrecomp.h>

#define G8(va)  (*(volatile uint8_t *)((uint8_t *)xbox_GetMemoryOffset() + (uint32_t)(va)))
#define G16(va) (*(volatile uint16_t *)((uint8_t *)xbox_GetMemoryOffset() + (uint32_t)(va)))
#define G32(va) (*(volatile uint32_t *)((uint8_t *)xbox_GetMemoryOffset() + (uint32_t)(va)))

int xbox_kernel_timer_state(uint32_t timer_va, long long *due_in_ms, int *signaled);
void xbox_kernel_timer_fire(uint32_t timer_va);

/* ---- save search --------------------------------------------------------------------------------------------- */

/* The title keeps its saves on \Device\Harddisk0\Partition1\UDATA\45410047\<folder>\<profile>.nfs; the runtime
 * says where that is on this machine. */
int nfsu1_newest_save(char *stem, size_t cap)
{
    char dir[1024];
    if (!xbox_translate_path("\\Device\\Harddisk0\\Partition1\\UDATA\\45410047", dir, sizeof dir)) {
        if (cap)
            stem[0] = 0;
        return 0;
    }
    return nfsu1_scan_saves(dir, stem, cap);
}

/* ---- timer watchdog ------------------------------------------------------------------------------------------ */

static uint8_t  env_rd8(void *c, uint32_t va) { (void)c; return G8(va); }
static uint16_t env_rd16(void *c, uint32_t va) { (void)c; return G16(va); }
static uint32_t env_rd32(void *c, uint32_t va) { (void)c; return G32(va); }
static void env_wr32(void *c, uint32_t va, uint32_t v) { (void)c; G32(va) = v; }
static unsigned long long env_now(void *c) { (void)c; return xbox_KeQueryInterruptTime(); }
static int env_state(void *c, uint32_t va, long long *ms, int *sig) { (void)c; return xbox_kernel_timer_state(va, ms, sig); }
static void env_fire(void *c, uint32_t va) { (void)c; xbox_kernel_timer_fire(va); }

/* The table's address is in [0x2DFDE4]. */
static void *watch_thread(void *arg)
{
    static const Nfsu1WatchEnv env = { NULL, env_rd8, env_rd16, env_rd32, env_wr32, env_now, env_state, env_fire };
    uint32_t seen[NFSU1_TIMER_ENTRIES] = { 0 };
    unsigned logged = 0;
    (void)arg;
    for (;;) {
        uint32_t table;
        sleep(1);
        table = G32(0x2DFDE4);
        if (table)
            nfsu1_watch_pass(&env, table, seen, &logged);
    }
    return NULL;
}

/* ---- R3 = next EA Trax song ---------------------------------------------------------------------------------- */

static int s_r3_down;

/* The music channel is the first one in the audio manager's list whose vtable is one of the two stream players. */
static void next_song(void)
{
    uint32_t manager = G32(0x2BEF9C), list = manager ? G32(manager + 0x104) : 0;
    for (int i = 0; list && i < 5; i++) {
        uint32_t ch = G32(list + 0x14 + 4 * i), idx, stream;
        if (!ch || (G32(ch) != 0x203500 && G32(ch) != 0x203770))
            continue;
        idx = G32(ch + 0x20);
        stream = idx <= 3 ? G32(ch + 0x2C + 4 * idx) : 0;
        if (!stream)
            continue;
        if (G32(stream + 0x14) == 1 && G32(stream + 0xC) == 0) {
            G32(stream + 0xC) = 2;
            fprintf(stderr, "[trax] R3: next song\n");
            return;
        }
    }
    fprintf(stderr, "[trax] R3: no music controller ready\n");
}

/* Game thread, after the title's XInputGetState filled the XINPUT_STATE at `state` (+4 buttons). The title reads each
 * connected port once per game step, port 0 first; only that first read counts. In a race the click is ours alone. */
void nfsu1_r3_pad_state(uint32_t state)
{
    static int on = -1;
    static unsigned long long last_step = ~0ull;
    unsigned long long step = nfsu1_steplock_steps();
    int down;
    if (on < 0) {
        const char *v = getenv("NFSU1_R3_NEXT_SONG");
        on = v && *v == '1';
    }
    if (!on || !state || step == last_step)
        return;
    last_step = step;
    down = (G16(state + 4) & 0x80) != 0;
    if (G32(0x283434) == 6) {          /* only a race takes the button */
        G16(state + 4) &= (uint16_t)~0x80;
        if (down && !s_r3_down)
            next_song();
    }
    s_r3_down = down;
}

/* ---- the settings menu pauses a race ------------------------------------------------------------------------- */

/* The race clock: [[0x273868]+0x14], 0 until the green light; it stops while the title's pause menu is up and after
 * the finish (docs/PORTING-nfsu.md "Pause"). It is read at every title pad read, once per game step. */
#define FLOW_STATE       0x00283434u
#define RACE_CLOCK_OWNER 0x00273868u

static unsigned s_pause_gen;          /* menu openings (render thread writes, game thread reads) */
static int s_pause_open;

/* The kit overlay, render thread: 1 when the menu opens, 0 when it closes. Only records the request; the press is
 * made on the game thread at the title's next pad read. Defining it also tells the overlay the game can pause (About). */
void overlay_host_pause(int paused)
{
    if (paused)
        __atomic_add_fetch(&s_pause_gen, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&s_pause_open, paused != 0, __ATOMIC_RELEASE);
}

/* Game thread, after the title's XInputGetState (sub_001ED1F7) filled the XINPUT_STATE at `state` (+0 packet number,
 * +4 buttons). The title reads each connected port once per game step, port 0 first; only that first read of a step
 * counts. With the menu never opened this only reads guest memory. */
void nfsu1_pause_pad_state(uint32_t state)
{
    static Nfsu1Pause s;
    static unsigned long long last_step = ~0ull;
    static uint32_t last_rc;
    static int have_rc;
    unsigned long long step = nfsu1_steplock_steps();
    uint32_t flow, owner, rc;
    int in_race, driving, stopped, event;
    unsigned add;

    if (step == last_step)
        return;
    last_step = step;
    flow = G32(FLOW_STATE);
    owner = flow == 6 ? G32(RACE_CLOCK_OWNER) : 0;
    rc = (owner >= 0x10000u && owner < 0x04000000u) || (owner >= 0x80000000u && owner < 0x84000000u) ? G32(owner + 0x14) : 0;
    in_race = flow == 6 && owner != 0;
    driving = in_race && have_rc && rc != 0 && rc != last_rc;
    stopped = in_race && have_rc && rc != 0 && rc == last_rc;
    add = nfsu1_pause_read(&s, __atomic_load_n(&s_pause_gen, __ATOMIC_ACQUIRE),
                           __atomic_load_n(&s_pause_open, __ATOMIC_ACQUIRE), driving, stopped, &event);
    last_rc = rc;
    have_rc = in_race;
    if (add && state) {
        G16(state + 4) |= (uint16_t)add;
        G32(state) ^= 0x80000000u;     /* a packet number the title has not seen, so it never skips this read */
    }
    if (event == NFSU1_PEV_PRESSED)
        fprintf(stderr, "[pause] menu opened while driving (race clock %u, race step %ld): Start sent\n", rc,
                nfsu1_steplock_race_step());
    else if (event == NFSU1_PEV_SKIPPED)
        fprintf(stderr, "[pause] menu opened, no Start: not driving (flow %u, race clock %u%s)\n", flow, rc,
                stopped ? ", stopped: paused or finished" : in_race && rc == 0 ? ", not started" : "");
    else if (event == NFSU1_PEV_CONFIRMED)
        fprintf(stderr, "[pause] the game is paused (race clock stopped at %u, race step %ld)\n", rc,
                nfsu1_steplock_race_step());
    else if (event == NFSU1_PEV_NOT_CONFIRMED)
        fprintf(stderr, "[pause] not confirmed: the race clock kept running (%u); not retried\n", rc);
}

void nfsu1_host_init(void)
{
    const char *w = getenv("NFSU1_TIMER_WATCH");
    if (!(w && *w == '0')) {
        pthread_t t;
        if (!pthread_create(&t, NULL, watch_thread, NULL))
            pthread_detach(t);
    }
}
