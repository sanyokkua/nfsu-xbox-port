/* SPDX-License-Identifier: MIT */
/* Quit safety: the writer count and last-activity clock of kernel_file_activity.c, and the quit wait on them. */
#include "kernel_file_activity.h"

#include <stdio.h>
#include <time.h>

static int fails;

static long long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        fails++;
    }
}

int main(void)
{
    int dummy_w, dummy_r, quiet;
    long long t0, took;

    /* nothing happened yet: quiet at once */
    t0 = now_ms();
    check(xbox_file_wait_quiet(50, 300) == 1 && now_ms() - t0 < 40, "idle start is quiet at once");

    /* a truncating create: +1 writer, clock stamped */
    xbox_file_note_open(&dummy_w, 1);
    check(xbox_file_writers_open() == 1, "writer counted on open");
    check(xbox_file_last_activity_us() > 0, "open stamps the clock");

    /* a read-only handle does not count, and closing it does not decrement */
    xbox_file_note_open(&dummy_r, 0);
    check(xbox_file_writers_open() == 1, "read handle not counted");
    xbox_file_note_close(&dummy_r);
    check(xbox_file_writers_open() == 1, "closing an uncounted handle does not decrement");

    /* the wait must not return early while the writer is open */
    t0 = now_ms();
    quiet = xbox_file_wait_quiet(50, 300);
    took = now_ms() - t0;
    check(quiet == 0, "open writer: wait times out");
    check(took >= 290 && took < 600, "open writer: wait runs to the cap");

    /* closing it: quiet only after the quiet time since the last activity */
    xbox_file_note_activity();
    xbox_file_note_close(&dummy_w);
    check(xbox_file_writers_open() == 0, "writer uncounted on close");
    xbox_file_note_close(&dummy_w);
    check(xbox_file_writers_open() == 0, "double close does not go negative");
    t0 = now_ms();
    quiet = xbox_file_wait_quiet(50, 300);
    took = now_ms() - t0;
    check(quiet == 1, "closed: quiet reached");
    check(took >= 45 && took < 250, "closed: returned after the quiet time, before the cap");

    puts(fails ? "quit_wait: FAILED" : "quit_wait: ok");
    return fails ? 1 : 0;
}
