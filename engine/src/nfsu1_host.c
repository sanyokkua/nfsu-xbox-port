/* Copyright (c) 2026 sanyokkua and contributors. MIT License (see LICENSES/MIT.txt).
 *
 * Helpers that run on host threads and never execute guest code: the save search for NFSU1_AUTOLOAD, a watchdog
 * for lost multimedia-timer firings, and the optional R3 = next song button. They read and write guest memory
 * directly, in single aligned words or bytes. */
#include "nfsu1_game.h"

#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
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

/* Where the runtime keeps the title's saves (UDATA, TDATA): <XDG_DATA_HOME or ~/.local/share>/xboxrecomp, which
 * xbox_path_init(dir, NULL) chose (kernel_path.c). The Mac app sets XDG_DATA_HOME to its player folder's saves/. */
static const char *save_dir(void)
{
    static char path[1024];
    const char *xdg = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    if (xdg && *xdg)
        snprintf(path, sizeof path, "%s/xboxrecomp", xdg);
    else
        snprintf(path, sizeof path, "%s/.local/share/xboxrecomp", home && *home ? home : ".");
    return path;
}

/* ---- save search --------------------------------------------------------------------------------------------- */

static int has_nfs_suffix(const char *name, size_t len)
{
    return len >= 5 && !strcasecmp(name + len - 4, ".nfs");
}

/* Scans <save dir>/UDATA/45410047/<folder>/<stem>.nfs. Returns how many saves exist; stem gets the newest one. */
int nfsu1_newest_save(char *stem, size_t cap)
{
    const char *root = save_dir();
    int count = 0;
    time_t newest = 0;
    DIR *top = opendir(root);
    struct dirent *e;

    if (cap)
        stem[0] = 0;
    if (!top)
        return 0;
    while ((e = readdir(top))) {
        char title[1024];
        DIR *tid;
        struct dirent *f;
        if (strcasecmp(e->d_name, "UDATA"))
            continue;
        snprintf(title, sizeof title, "%s/%s/45410047", root, e->d_name);
        if (!(tid = opendir(title)))
            continue;
        while ((f = readdir(tid))) {
            char folder[1536];
            DIR *fd;
            struct dirent *g;
            if (f->d_name[0] == '.')
                continue;
            snprintf(folder, sizeof folder, "%s/%s", title, f->d_name);
            if (!(fd = opendir(folder)))
                continue;
            while ((g = readdir(fd))) {
                char path[2048];
                struct stat st;
                size_t len = strlen(g->d_name);
                if (!has_nfs_suffix(g->d_name, len) || len - 4 > 31)
                    continue;
                snprintf(path, sizeof path, "%s/%s", folder, g->d_name);
                if (stat(path, &st))
                    continue;
                count++;
                if (st.st_mtime >= newest && cap > len - 4) {
                    newest = st.st_mtime;
                    memcpy(stem, g->d_name, len - 4);
                    stem[len - 4] = 0;
                }
            }
            closedir(fd);
        }
        closedir(tid);
    }
    closedir(top);
    return count;
}

/* ---- timer watchdog ------------------------------------------------------------------------------------------ */
/* The title's timeSetEvent service keeps 63 entries of 0x44 bytes at the address in [0x2DFDE4]:
 * KTIMER +0, callback +0x28, active +0x30, id +0x32, due time +0x34 (100 ns units). A firing that the host lost
 * stops the autosave delay and the music. An entry that is overdue by 2 s, not armed, not signalled, and seen so on
 * two passes in a row with the same id is fired by hand. */

enum { TIMER_ENTRIES = 63, TIMER_SIZE = 0x44, LATE_100NS = 20000000, LOG_LIMIT = 32 };

static void *watch_thread(void *arg)
{
    uint16_t seen[TIMER_ENTRIES] = { 0 };      /* id + 1 of an entry that looked lost last pass (0: none) */
    unsigned logged = 0;
    (void)arg;
    for (;;) {
        uint32_t table;
        sleep(1);
        table = G32(0x2DFDE4);
        if (!table)
            continue;
        unsigned long long now = xbox_KeQueryInterruptTime();
        for (int k = 0; k < TIMER_ENTRIES; k++) {
            uint32_t va = table + k * TIMER_SIZE;
            unsigned id = G16(va + 0x32);
            unsigned long long due = ((unsigned long long)G32(va + 0x38) << 32) | G32(va + 0x34);
            long long ms;
            int signaled;
            if (!G8(va + 0x30) || due > now || now - due <= LATE_100NS ||
                xbox_kernel_timer_state(va, &ms, &signaled) != 0 || signaled) {
                seen[k] = 0;
                continue;
            }
            if (seen[k] != (uint16_t)(id + 1)) {
                seen[k] = (uint16_t)(id + 1);
                continue;
            }
            seen[k] = 0;
            xbox_kernel_timer_fire(va);
            G32(table + 0x10C0) = 1;
            if (logged++ < LOG_LIMIT)
                fprintf(stderr, "[timer] timeSetEvent timer %u (id %04X, callback %08X) lost its firing %llu ms ago; "
                                "fired it\n", k, id, G32(va + 0x28), (now - due) / 10000);
        }
    }
    return NULL;
}

/* ---- R3 = next EA Trax song ---------------------------------------------------------------------------------- */

static int s_r3_down;

/* The music channel is the first one in the audio manager's list whose vtable is one of the two stream players. */
static void next_song(void)
{
    uint32_t list = G32(G32(0x2BEF9C) + 0x104);
    for (int i = 0; i < 5; i++) {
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
