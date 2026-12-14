/* Copyright (c) 2026 sanyokkua and contributors. MIT License (see LICENSES/MIT.txt).
 *
 * Helpers that run on host threads and never execute guest code: the save search for NFSU1_AUTOLOAD, the thread
 * for the timer watchdog (the decision is in nfsu1_logic.c), and the optional R3 = next song button. They read and
 * write guest memory directly, in single aligned words or bytes. */
#include "nfsu1_game.h"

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
extern void (*usb_gamepad_report_hook)(int dev, uint8_t *digital);

const char *nfsu1_game_dir(void)
{
    const char *d = getenv("NFSU2_GAME_DIR");
    return d && *d ? d : "game";
}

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

static void pad_report(int dev, uint8_t *digital)
{
    int down = (*digital & 0x80) != 0;
    if (dev != 0)
        return;
    if (G32(0x283434) != 6) {          /* only a race takes the button */
        s_r3_down = down;
        return;
    }
    *digital &= (uint8_t)~0x80;
    if (down && !s_r3_down)
        next_song();
    s_r3_down = down;
}

void nfsu1_host_init(void)
{
    const char *w = getenv("RECOMP_TIMER_WATCH"), *r3 = getenv("NFSU1_R3_NEXT_SONG");
    if (!(w && *w == '0')) {
        pthread_t t;
        if (!pthread_create(&t, NULL, watch_thread, NULL))
            pthread_detach(t);
    }
    if (r3 && *r3 == '1')
        usb_gamepad_report_hook = pad_report;
}
