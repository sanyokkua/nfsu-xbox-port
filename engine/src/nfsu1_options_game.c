/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 sanyokkua and contributors. MIT License (see LICENSES/MIT.txt).
 *
 * The extra rows on Options > Camera and the settings behind them. The rows are drawn by the hooks file; this
 * file owns the values: the choice of each row, nfsu1x_options.txt, and the renderer switches the choices drive.
 * The overlay (Settings menu) reads and writes the same values through nfsu1_option_get/set. */
#include "nfsu1_game.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(NFSU2_METAL)
#define HAVE_VIDEO_ROWS 1
/* Renderer switches (mtl_render.m). A scale of 0 leaves the size to RECOMP_GL_SCALE. */
extern volatile int nv2a_vk_scale_pct, nv2a_vk_cube_maps, nv2a_vk_fxaa, nv2a_vk_aniso, nv2a_vk_square;
#else
#define HAVE_VIDEO_ROWS 0
#endif

enum { ROW_REFLECT, ROW_SCALE, ROW_AA, ROW_ANISO, ROW_SQUARE, ROW_TOTAL };
#define OPTIONS_FILE "nfsu1x_options.txt"

typedef struct {
    const char *label;
    int n;
    const char *text[10];
    const int value[10];     /* what the choice means: percent, anisotropy level, or the flag itself */
} Row;

static const Row s_rows[ROW_TOTAL] = {
    { "Car Reflections:",   2, { "Off", "On" },                         { 0, 1 } },
    { "Resolution Scale:", 10, { "1x", "1.5x", "2x", "2.5x", "3x", "4x", "5x", "6x", "7x", "8x" },
                            { 100, 150, 200, 250, 300, 400, 500, 600, 700, 800 } },
    { "Anti-Aliasing:",     2, { "Off", "On" },                         { 0, 1 } },
    { "Anisotropic:",       5, { "Off", "2x", "4x", "8x", "16x" },      { 1, 2, 4, 8, 16 } },
    { "Square Pixels:",     2, { "Off", "On" },                         { 0, 1 } },
};

/* Resolution Scale with nothing saved: the settings menu's first-run step (src/overlay/nfsu1_options.cpp: this display's
 * best step, no higher than the step measured smooth in races; 2x when the display is unknown). */
int nfsu1_scale_first_run(void);

static int s_choice[ROW_TOTAL] = { 1, 2, 1, 4, 1 };
static int s_scale_saved;       /* the scale was chosen by the player (file or row), so the file keeps it */

const char *nfsu1_row_label(int row) { return s_rows[row].label; }
const char *nfsu1_row_text(int row) { return s_rows[row].text[s_choice[row]]; }
int nfsu1_reflections_on(void) { return s_choice[ROW_REFLECT] != 0; }

static int value_of(int row) { return s_rows[row].value[s_choice[row]]; }

static void apply_reflections(void)
{
#if HAVE_VIDEO_ROWS
    nv2a_vk_cube_maps = value_of(ROW_REFLECT);
#endif
}

static void apply_scale(void)
{
#if HAVE_VIDEO_ROWS
    nv2a_vk_scale_pct = value_of(ROW_SCALE);
#endif
}

static void apply_sampling(void)
{
#if HAVE_VIDEO_ROWS
    nv2a_vk_fxaa = value_of(ROW_AA);
    nv2a_vk_aniso = value_of(ROW_ANISO);
    nv2a_vk_square = value_of(ROW_SQUARE);
#endif
}

static void log_state(void)
{
#if HAVE_VIDEO_ROWS
    fprintf(stderr, "[options] car reflections %s, resolution scale %d%%%s, anti-aliasing %s, "
                    "anisotropic %dx, square pixels %s\n",
            s_choice[ROW_REFLECT] ? "on" : "off", value_of(ROW_SCALE),
            nv2a_vk_scale_pct == 0 ? " (RECOMP_GL_SCALE)" : "",
            s_choice[ROW_AA] ? "on" : "off", value_of(ROW_ANISO), s_choice[ROW_SQUARE] ? "on" : "off");
#else
    fprintf(stderr, "[options] car reflections %s\n", s_choice[ROW_REFLECT] ? "on" : "off");
#endif
}

static void save_file(void)
{
    FILE *f = fopen(OPTIONS_FILE ".tmp", "w");   // written whole, then renamed: a crash never leaves half a file
    if (!f) {
        fprintf(stderr, "[options] cannot write " OPTIONS_FILE "\n");
        return;
    }
    fprintf(f, "reflections=%d\n", s_choice[ROW_REFLECT]);
    if (s_scale_saved)
        fprintf(f, "scale=%d\n", value_of(ROW_SCALE));
    fprintf(f, "fxaa=%d\naniso=%d\nsquare=%d\n", s_choice[ROW_AA], value_of(ROW_ANISO), s_choice[ROW_SQUARE]);
    if (fclose(f) != 0 || rename(OPTIONS_FILE ".tmp", OPTIONS_FILE) != 0) {
        fprintf(stderr, "[options] cannot write " OPTIONS_FILE "\n");
        remove(OPTIONS_FILE ".tmp");
    }
}

static int choice_for_value(int row, int value)
{
    for (int i = 0; i < s_rows[row].n; i++)
        if (s_rows[row].value[i] == value)
            return i;
    return -1;
}

static void read_file(void)
{
    char line[128];
    FILE *f = fopen(OPTIONS_FILE, "r");
    if (!f)
        return;
    while (fgets(line, sizeof line, f)) {
        const char *v;
        int c;
        if (!strncmp(line, "reflections=", 12))      s_choice[ROW_REFLECT] = line[12] != '0';
        else if (!strncmp(line, "fxaa=", 5))         s_choice[ROW_AA] = line[5] != '0';
        else if (!strncmp(line, "square=", 7))       s_choice[ROW_SQUARE] = line[7] != '0';
        else if (!strncmp(line, "aniso=", 6)) {
            if ((c = choice_for_value(ROW_ANISO, atoi(line + 6))) >= 0)
                s_choice[ROW_ANISO] = c;
        } else if (!strncmp(line, "scale=", 6)) {
            v = line + 6;
            if ((c = choice_for_value(ROW_SCALE, atoi(v))) >= 0) {
                s_choice[ROW_SCALE] = c;
                s_scale_saved = 1;
            }
        }
    }
    fclose(f);
}

/* The row shows the step nearest to RECOMP_GL_SCALE (a factor such as 2.4) until the player picks one. */
static void show_env_scale(const char *env)
{
    double want = strtod(env, NULL) * 100.0, best = 1e9;
    for (int i = 0; i < s_rows[ROW_SCALE].n; i++) {
        double d = fabs(s_rows[ROW_SCALE].value[i] - want);
        if (d < best) {
            best = d;
            s_choice[ROW_SCALE] = i;
        }
    }
}

void nfsu1_options_load(void)
{
    const char *env;
    read_file();
    if (!s_scale_saved) {
        int c = nfsu1_scale_first_run();
        if (c >= 0 && c < s_rows[ROW_SCALE].n)
            s_choice[ROW_SCALE] = c;
    }
    apply_reflections();
#if HAVE_VIDEO_ROWS
    env = getenv("RECOMP_GL_SCALE");
    if (!s_scale_saved && env && *env)
        show_env_scale(env);
    else
        apply_scale();
#else
    (void)env;
#endif
    apply_sampling();
    log_state();
}

/* One change, from the game's row or from the overlay. */
static void change(int row, int choice)
{
    s_choice[row] = choice;
    if (row == ROW_REFLECT)
        apply_reflections();
    else if (row == ROW_SCALE) {
        s_scale_saved = 1;
        apply_scale();
    } else
        apply_sampling();
    save_file();
    log_state();
}

void nfsu1_row_step(int row, int dir)
{
    int n = s_rows[row].n;
    change(row, (s_choice[row] + (dir > 0 ? 1 : n - 1)) % n);
}

int nfsu1_option_get(int which)
{
    if (which < 0 || which >= NFSU1_ROWS)
        return 0;
    return s_choice[which];
}

void nfsu1_option_set(int which, int choice)
{
    if (which < 0 || which >= NFSU1_ROWS || choice < 0 || choice >= s_rows[which].n)
        return;
    change(which, choice);
}
