/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 sanyokkua and contributors. MIT License (see LICENSES/MIT.txt).
 *
 * Decisions that need no runtime and no guest: the save scan, the timer watchdog's pass, the HUD edge rule, the
 * step lock's pacing. The
 * hooks and the host helpers call them; tests/logic_test.c calls them with fake memory. */
#include "nfsu.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* ---- save scan ------------------------------------------------------------------------------------------------ */
/* A save is <title_dir>/<folder>/<stem>.nfs. */

enum { STEM_MAX = 31 };

/* Length of the stem of a save's file name, 0 when it is not one. */
static size_t save_stem_len(const char *name)
{
    size_t len = strlen(name);

    if (len < 5 || len > STEM_MAX + 4 || strcasecmp(name + len - 4, ".nfs") != 0)
        return 0;
    return len - 4;
}

int nfsu1_scan_saves(const char *title_dir, char *stem, size_t cap)
{
    DIR *title = title_dir ? opendir(title_dir) : NULL;
    struct dirent *folder, *file;
    time_t newest = 0;
    int count = 0;

    if (cap)
        stem[0] = 0;
    if (!title)
        return 0;
    while ((folder = readdir(title)) != NULL) {
        char path[1024];                            /* PATH_MAX: opendir takes nothing longer */
        DIR *saves;

        if (folder->d_name[0] == '.' ||
            snprintf(path, sizeof path, "%s/%s", title_dir, folder->d_name) >= (int)sizeof path ||
            (saves = opendir(path)) == NULL)
            continue;
        while ((file = readdir(saves)) != NULL) {
            size_t len = save_stem_len(file->d_name);
            struct stat st;

            if (!len || fstatat(dirfd(saves), file->d_name, &st, 0) != 0)
                continue;
            count++;
            if (len < cap && (!stem[0] || st.st_mtime > newest)) {      /* an empty stem: none chosen yet */
                newest = st.st_mtime;
                memcpy(stem, file->d_name, len);
                stem[len] = 0;
            }
        }
        closedir(saves);
    }
    closedir(title);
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

/* An object whose horizontal centre is left of 280 or right of 360 (on the 640-wide 4:3 screen) moves outward to
 * the edge of a picture `aspect` wide (width / height): by 320 * (aspect * 3/4 - 1), a sixth of 640 at 16:9;
 * anything near the middle stays. */
float nfsu1_hud_shift(float centre, float aspect)
{
    float by = 320.0f * (aspect * 0.75f - 1.0f);
    if (by < 0.5f)                              /* 4:3 (3/4 * 4/3 is not exactly 1 in float) */
        return 0.0f;
    if (centre < 280.0f)
        return -by;
    if (centre > 360.0f)
        return by;
    return 0.0f;
}

/* ---- step lock ------------------------------------------------------------------------------------------------ */

/* The title computes a step from the frame time it measures (sub_001410D0). The lock hands it a fixed frame time
 * instead, and paces the flips so that one step of N vblanks is shown for N vblanks on average: a flip that is due
 * (or late) goes out at the next vblank, which catches up a late frame with shorter ones and keeps every step the
 * same size. More than 4 steps behind (a load, a long stall) is given up instead: game time pauses there, as a
 * paused game would, rather than running fast for seconds afterwards. */
#define NFSU1_LOCK_MAX_STEPS_BEHIND 4

int nfsu1_interval_vblanks(int field)
{
    return field == 2 ? 2 : field == 3 ? 4 : 1;
}

int nfsu1_interval_field(int vblanks)
{
    return vblanks >= 4 ? 3 : vblanks == 2 ? 2 : 1;
}

float nfsu1_lock_dt(int xbox_vblanks)
{
    return (float)(xbox_vblanks * 1001.0 / 60000.0);
}

void nfsu1_lock_reset(Nfsu1Lock *s)
{
    s->due = -1;
    s->dropped = 0;
    s->late = 0;
}

void nfsu1_lock_step(Nfsu1Lock *s, long long now, int vblanks)
{
    s->due = (s->due < 0 ? now : s->due) + vblanks;
}

int nfsu1_lock_flip(Nfsu1Lock *s, long long now, int title_vblanks)
{
    long long behind = now + 1 - s->due;       /* the earliest this flip can show is the next vblank */

    if (behind > (long long)NFSU1_LOCK_MAX_STEPS_BEHIND * title_vblanks) {
        s->dropped += behind;
        s->due = now + 1;
        return 1;
    }
    if (behind >= 0) {
        if (title_vblanks > 1)
            s->late++;
        return 1;
    }
    return title_vblanks;
}

/* ---- overlay pause -------------------------------------------------------------------------------------------- */

/* Decided once per opening, at the first read after it: only while driving (a running race, not already paused), so
 * a Start press can never un-pause the title's own pause, skip a results screen or act in a menu. Start is held for
 * at most NFSU1_PAUSE_PRESS_READS reads and let go as soon as the pause is on; then the pause must show within
 * NFSU1_PAUSE_CONFIRM_READS reads. Nothing is sent on close: the title's pause menu stays, as on the console. */
unsigned nfsu1_pause_read(Nfsu1Pause *s, unsigned gen, int open, int driving, int paused, int *event)
{
    *event = NFSU1_PEV_NONE;
    if (s->phase == 0) {
        if (!open || gen == s->gen_done)
            return 0;
        s->gen_done = gen;
        if (!driving || paused) {
            *event = NFSU1_PEV_SKIPPED;
            return 0;
        }
        s->phase = 1;
        s->reads = 0;
        *event = NFSU1_PEV_PRESSED;
    }
    if (s->phase == 1) {
        if (!paused && s->reads < NFSU1_PAUSE_PRESS_READS) {
            s->reads++;
            return 0x10;
        }
        s->phase = 2;
    }
    if (paused) {
        s->phase = 0;
        *event = NFSU1_PEV_CONFIRMED;
    } else if (++s->reads >= NFSU1_PAUSE_PRESS_READS + NFSU1_PAUSE_CONFIRM_READS) {
        s->phase = 0;
        *event = NFSU1_PEV_NOT_CONFIRMED;
    }
    return 0;
}

/* ---- detail distance ---- */

float nfsu1_detail_factor(const char *value)
{
    if (value && (!strcmp(value, "2") || !strcmp(value, "4") || !strcmp(value, "6") || !strcmp(value, "8")))
        return (float)atoi(value);
    return 1.0f;
}

int nfsu1_detail_size(int size, float factor)
{
    double s;
    if (size <= 0 || !(factor > 1.0f && factor <= 8.0f))
        return size;
    s = (double)size * factor;
    return s > 2e9 ? (size > 2000000000 ? size : 2000000000) : (int)s;
}

/* ---- pad replay rows ------------------------------------------------------------------------------------------ */

static int hex_digit(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

int nfsu1_pad_row(const char *line, unsigned long long *step, long *race, uint8_t pad[18])
{
    const char *p = line;
    char *end;
    unsigned long long st;
    long r;
    uint8_t b[18];
    int i;

    while (*p == ' ' || *p == '\t')
        p++;
    if (*p < '0' || *p > '9')
        return 0;
    errno = 0;
    st = strtoull(p, &end, 10);
    if (errno || (*end != ' ' && *end != '\t'))
        return 0;
    for (p = end; *p == ' ' || *p == '\t'; p++)
        ;
    if (*p != '-' && (*p < '0' || *p > '9'))
        return 0;
    errno = 0;
    r = strtol(p, &end, 10);
    if (errno || end == p || (*end != ' ' && *end != '\t'))
        return 0;
    for (p = end; *p == ' ' || *p == '\t'; p++)
        ;
    for (i = 0; i < 36; i++) {
        int v = hex_digit(p[i]);
        if (v < 0)
            return 0;
        b[i / 2] = (uint8_t)(i & 1 ? b[i / 2] << 4 | v : v);
    }
    for (p += 36; *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'; p++)
        ;
    if (*p)
        return 0;
    *step = st;
    *race = r;
    memcpy(pad, b, sizeof b);
    return 1;
}
