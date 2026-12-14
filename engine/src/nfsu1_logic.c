/* Copyright (c) 2026 sanyokkua and contributors. MIT License (see LICENSES/MIT.txt).
 *
 * Decisions that need no runtime and no guest: the save scan, the timer watchdog's pass, the HUD edge rule. The
 * hooks and the host helpers call them; tests/nfsu1_logic_test.c calls them with fake memory. */
#include "nfsu1_game.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* ---- save scan ------------------------------------------------------------------------------------------------ */

/* <title dir>/<folder>/<stem>.nfs. Folders starting with '.' are skipped. A file counts when its name is at least
 * 5 characters, ends in .nfs in any case, has a stem of at most 31 characters, and can be stat'ed. The newest
 * modification time wins; on a tie the later one in directory order. */
int nfsu1_scan_saves(const char *title_dir, char *stem, size_t cap)
{
    int count = 0;
    time_t newest = 0;
    DIR *top = opendir(title_dir);
    struct dirent *f;

    if (cap)
        stem[0] = 0;
    if (!top)
        return 0;
    while ((f = readdir(top))) {
        char folder[1536];
        DIR *fd;
        struct dirent *g;
        if (f->d_name[0] == '.')
            continue;
        snprintf(folder, sizeof folder, "%s/%s", title_dir, f->d_name);
        if (!(fd = opendir(folder)))
            continue;
        while ((g = readdir(fd))) {
            char path[2048];
            struct stat st;
            size_t len = strlen(g->d_name);
            if (len < 5 || strcasecmp(g->d_name + len - 4, ".nfs") || len - 4 > 31)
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
    closedir(top);
    return count;
}

/* ---- timer watchdog ------------------------------------------------------------------------------------------- */
/* The title's timeSetEvent service keeps 63 entries of 0x44 bytes: KTIMER +0, callback +0x28, active +0x30,
 * id +0x32, due time +0x34 (100 ns units); the table's wake word is at +0x10C0. A firing the host lost stops the
 * autosave delay and the music. An entry overdue by more than 2 s, not armed and not signalled, and seen so on two
 * passes in a row with the same id, is fired by hand. */

enum { LATE_100NS = 20000000, LOG_LIMIT = 32 };

int nfsu1_watch_pass(const Nfsu1WatchEnv *env, uint32_t table, uint32_t seen[NFSU1_TIMER_ENTRIES], unsigned *logged)
{
    unsigned long long now = env->now(env->ctx);
    int fired = 0;

    for (int k = 0; k < NFSU1_TIMER_ENTRIES; k++) {
        uint32_t va = table + (uint32_t)k * NFSU1_TIMER_SIZE;
        uint32_t id = env->rd16(env->ctx, va + 0x32);
        unsigned long long due = ((unsigned long long)env->rd32(env->ctx, va + 0x38) << 32) |
                                 env->rd32(env->ctx, va + 0x34);
        long long ms = 0;
        int signaled = 0;

        if (!env->rd8(env->ctx, va + 0x30) || due > now || now - due <= LATE_100NS ||
            env->timer_state(env->ctx, va, &ms, &signaled) != 0 || signaled) {
            seen[k] = 0;
            continue;
        }
        if (seen[k] != id + 1) {
            seen[k] = id + 1;
            continue;
        }
        seen[k] = 0;
        env->timer_fire(env->ctx, va);
        env->wr32(env->ctx, table + 0x10C0, 1);
        fired++;
        if ((*logged)++ < LOG_LIMIT)
            fprintf(stderr, "[timer] timeSetEvent timer %u (id %04X, callback %08X) lost its firing %llu ms ago; "
                            "fired it\n", (unsigned)k, id, env->rd32(env->ctx, va + 0x28), (now - due) / 10000);
    }
    return fired;
}

/* ---- race HUD ------------------------------------------------------------------------------------------------- */

/* An object whose horizontal centre is left of 280 or right of 360 (on the 640-wide 4:3 screen) moves outward by
 * a sixth of the width, to the 16:9 edge; anything near the middle stays. */
float nfsu1_hud_shift(float centre)
{
    if (centre < 280.0f)
        return -(640.0f / 6.0f);
    if (centre > 360.0f)
        return 640.0f / 6.0f;
    return 0.0f;
}
