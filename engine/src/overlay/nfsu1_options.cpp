// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The porting kit authors and the NFS Underground (Xbox) port authors
//
// nfsu1_options.cpp: NFS Underground's table for the settings overlay (overlay/overlay_options.h; spec:
// porting-kit docs/settings-overlay.md, sections 7 and 8). Rows are the port's own: the Metal renderer's picture
// options and picture effects, the game's Options > Camera rows (src/nfsu1_options_game.c), the host's sound
// volume and the keyboard.
//
// Not here, because they hook NFSU2's own code and have no NFSU1 version yet: 120 fps, Vibration and Motion Blur.
// Detail Distance is NFSU1's own (nfsu1_hooks.c: sub_0004C0E0 and the car table).
//
// Live: every row. 60 fps changes between races (src/nfsu1_steplock.c), so a race never changes its step half way.
//
// No Frame Rate row: the races always run at the Xbox's 30 fps, the step lock (src/nfsu1_steplock.c); 60 fps
// changes the game's physics, so it is the one Tweak.
#include <cstdlib>
#include <string>

#include "core/resolution_scale.h"
#include "overlay.h"
#include "overlay_options.h"

#ifndef NFSU2_PORT_VERSION
#define NFSU2_PORT_VERSION "dev"
#endif
#ifndef NFSU2_PORT_COMMIT
#define NFSU2_PORT_COMMIT "local"
#endif
// The highest Resolution Scale step measured smooth in a race (engine/CMakeLists.txt; docs/settings-audit.md): at the
// game's own 30 fps (the default) and with the 60 fps tweak. 0: no cap.
#ifndef GAME_SCALE_SMOOTH_MAX
#define GAME_SCALE_SMOOTH_MAX 0
#endif
#ifndef GAME_SCALE_SMOOTH_MAX_60
#define GAME_SCALE_SMOOTH_MAX_60 0
#endif

using namespace ov;

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

// The game's Options rows (nfsu1_options_game.c) and the renderer's switches.
extern "C" {
int nfsu1_option_get(int which);
void nfsu1_option_set(int which, int choice);
void nv2a_mtl_post_reload(void);
void xa2_set_master_volume(float v);
extern volatile int nv2a_mtl_fps_overlay, nv2a_mtl_fps_corner, nv2a_mtl_fps_size;
extern volatile float nfsu1_detail_distance;   // nfsu1_hooks.c
extern volatile int nfsu1_fps60_want;          // nfsu1_steplock.c
void nfsu1_picture_set(const char *screen);    // apple/mac_main.c
double xbox_video_aspect(void);               // kernel_xbox.c: the picture's shape, 4:3 .. 16:9
}

enum { OPT_REFLECTIONS, OPT_SCALE, OPT_FXAA, OPT_ANISO, OPT_SQUARE };

static const char *const k_off_on[] = {"Off", "On"};
static const char *const k_01[] = {"0", "1"};

// ---- Graphics ----
static const char *const k_display[] = {"Window", "Full Screen"};
static void apply_display(int choice, int at_start) {
  if (!at_start) overlay_request(choice ? OVERLAY_REQ_FULLSCREEN_ON : OVERLAY_REQ_FULLSCREEN_OFF, "");   // the main thread does it
}

// ---- Resolution Scale ----
// The base is the Xbox's own 640x480 (measured: a 1x frame is 640x480; with Square Pixels on, the picture's shape at
// 480 lines, 853x480 at 16:9; docs/settings-audit.md); the steps are the game's own (nfsu1_options_game.c), with halves
// at 1.5x and 2.5x. Each choice names its size and tier, the help the best step for the display (the kit's
// resolution_scale.h; its step functions take whole steps, so the halves are done here). Tiers go by lines only.
enum { BASE_W = 640, BASE_H = 480, ROW_SCALE_AT = 1 };
static const char *const k_scale_name[] = {"1x", "1.5x", "2x", "2.5x", "3x", "4x", "5x", "6x", "7x", "8x"};
static const int k_scale_pct[] = {100, 150, 200, 250, 300, 400, 500, 600, 700, 800};
enum { N_SCALE = COUNT(k_scale_pct), SCALE_UNKNOWN = 2 /* 2x when the display is unknown */ };
static const char *k_scale[N_SCALE] = {"1x", "1.5x", "2x", "2.5x", "3x", "4x", "5x", "6x", "7x", "8x"};   // sizes added
static int get_scale(void) { return nfsu1_option_get(OPT_SCALE); }
static void set_scale(int choice) { nfsu1_option_set(OPT_SCALE, choice); }
static int scale_row_update(void);

static int scale_lines(int i) { return BASE_H * k_scale_pct[i] / 100; }
static double g_widen = 1.0;   // Square Pixels: the columns widen to the picture's shape (nv2a_post.m), as 4:3 x widen
static std::string scale_size(int i) {
  return std::to_string((int)(BASE_W * k_scale_pct[i] / 100 * g_widen + 0.5)) + "\xC3\x97" + std::to_string(scale_lines(i));
}
// The smallest step that fills the picture's lines (the last one if none does); -1 when they are unknown.
static int scale_best(int lines) {
  if (lines <= 0) return -1;
  for (int i = 0; i < N_SCALE; i++)
    if (scale_lines(i) >= lines) return i;
  return N_SCALE - 1;
}
// The step of a whole-step cap (3 = "3x"); -1 for no cap.
static int scale_cap(int cap) {
  for (int i = N_SCALE - 1; cap > 0 && i >= 0; i--)
    if (k_scale_pct[i] <= cap * 100) return i;
  return -1;
}
// The picture's shape for the best step: the Picture row's choice (NFSU2_SCREEN; 16:9 before the settings load, and
// for Reset all, which puts Picture back to 16:9), as the host draws it: 4:3, 16:9, or Screen, which follows the display
// between 4:3 and 16:9. The height is the full 480 lines.
static void picture_shape(int dw, int dh, int *aw, int *ah, bool default_picture = false) {
  const char *s = default_picture ? nullptr : std::getenv("NFSU2_SCREEN");
  std::string v = s ? s : "fit";
  if (v == "4:3") { *aw = 4; *ah = 3; return; }
  if (v != "screen" || dw <= 0 || dh <= 0 || (long)dw * 9 >= (long)dh * 16) { *aw = 16; *ah = 9; return; }
  if ((long)dw * 3 <= (long)dh * 4) { *aw = 4; *ah = 3; return; }
  *aw = dw; *ah = dh;
}
static int display_lines(int *dw, int *dh, bool default_picture = false) {
  int aw = 16, ah = 9;
  if (!overlay_host_display_pixels(dw, dh)) *dw = *dh = 0;
  picture_shape(*dw, *dh, &aw, &ah, default_picture);
  return picture_lines(*dw, *dh, aw, ah);
}
// The step the row starts with when nothing is saved: the display's best, capped at the step measured smooth at 30 fps.
static int scale_default(bool default_picture) {
  int dw = 0, dh = 0, best = scale_best(display_lines(&dw, &dh, default_picture)), cap = scale_cap(GAME_SCALE_SMOOTH_MAX);
  int def = best >= 0 ? best : SCALE_UNKNOWN;
  return cap >= 0 && def > cap ? cap : def;
}

static const char *const k_screen[] = {"4:3", "16:9", "Screen"};
static const char *const k_screen_v[] = {"4:3", "fit", "screen"};   // "fit" kept: the 16:9 of earlier versions
static void apply_picture(int choice, int at_start) {   // at start the host has set the shape already (set_picture_shape)
  if (!at_start) nfsu1_picture_set(k_screen_v[choice]);
}


static void apply_fps_counter(int choice, int) { nv2a_mtl_fps_overlay = choice; }
static const char *const k_fps_corner[] = {"Top left", "Top right", "Bottom left", "Bottom right"};
static const char *const k_fps_corner_v[] = {"top_left", "top_right", "bottom_left", "bottom_right"};
static void apply_fps_corner(int choice, int) { nv2a_mtl_fps_corner = choice; }
static const char *const k_fps_size[] = {"Small", "Medium", "Large"};
static const char *const k_fps_size_v[] = {"small", "medium", "large"};
static void apply_fps_size(int choice, int) { nv2a_mtl_fps_size = choice; }

static int get_fxaa(void) { return nfsu1_option_get(OPT_FXAA); }
static void set_fxaa(int choice) { nfsu1_option_set(OPT_FXAA, choice); }
static const char *const k_aniso[] = {"Off", "2x", "4x", "8x", "16x"};
static int get_aniso(void) { return nfsu1_option_get(OPT_ANISO); }
static void set_aniso(int choice) { nfsu1_option_set(OPT_ANISO, choice); }
static int get_square(void) { return nfsu1_option_get(OPT_SQUARE); }
static void set_square(int choice) { nfsu1_option_set(OPT_SQUARE, choice); }
static int get_refl(void) { return nfsu1_option_get(OPT_REFLECTIONS); }
static void set_refl(int choice) { nfsu1_option_set(OPT_REFLECTIONS, choice); }

static const char *const k_detail[] = {"Original", "2x", "4x", "6x", "8x"};
static const char *const k_detail_v[] = {"1", "2", "4", "6", "8"};
static void apply_detail(int choice, int) { static const float k[] = {1.0f, 2.0f, 4.0f, 6.0f, 8.0f}; nfsu1_detail_distance = k[choice]; }

static void apply_fps60(int choice, int) { nfsu1_fps60_want = choice; }

static const char *const k_gamma[] = {"Original", "Modern", "Warm"};
static const char *const k_gamma_v[] = {"original", "modern", "warm"};
static void apply_gamma(int, int at_start) {          // the core has already set NFSU2_GAMMA
  if (!at_start) nv2a_mtl_post_reload();
}

// Bloom + AO was removed in 0.2.1: the screen-space AO shaded flat road in hard bands under bridges and along walls
// (docs/PORTING.md "Backport from NFS Underground 2"). The renderer keeps NFSU2_AO for tests only.
static const char *const k_fx[] = {"Off", "Bloom"};
static const char *const k_fx_v[] = {"off", "bloom"};
static void apply_fx(int choice, int at_start) {
  // NFSU2_AO and NFSU2_BLOOM are what the renderer reads. At start a value set by hand wins; on a change always.
  setenv("NFSU2_AO", "0", !at_start);
  setenv("NFSU2_BLOOM", choice == 0 ? "0" : "0.35", !at_start);
  if (!at_start) nv2a_mtl_post_reload();
}

// ---- Sound ----
static const char *const k_pct[] = {"0%", "10%", "20%", "30%", "40%", "50%", "60%", "70%", "80%", "90%", "100%"};
static const char *const k_pct_v[] = {"0", "10", "20", "30", "40", "50", "60", "70", "80", "90", "100"};
static void apply_volume(int choice, int) { xa2_set_master_volume((float)choice / 10.0f); }

// ---- Controls ----
static const char *const k_kbd[] = {"Off", "Without a controller", "Always"};
static const char *const k_kbd_v[] = {"0", "1", "2"};
static void apply_keyboard(int choice, int) {        // the choice's value, as the kit's keys mode (NFSU2_KEYBOARD: 0, 1, 2)
  static const int mode[] = {KEYS_OFF, KEYS_NO_PAD, KEYS_ALWAYS};
  overlay_set_keys_mode(mode[choice]);
}

// ---- the table ----
static OverlayRow g_rows[] = {
  // Graphics
  {OV_GRAPHICS, "Display", "Display mode",
   "Shows the game in a window or on the whole screen.", "Full Screen covers the whole display, also around the notch.",
   "None. F11 also switches, for this run only.",
   k_display, COUNT(k_display), 1, 0, 0, "NFSU2_FULLSCREEN", k_01, apply_display, 0, 0, 0, 0, 0},
  {OV_GRAPHICS, 0, "Resolution Scale",
   "Draws the game at a multiple of the Xbox's own 640×480: real extra detail, not a stretched picture.",
   "A sharper picture in races and menus.",   /* rewritten each frame by scale_row_update */
   "Bigger scales need a faster Mac and more graphics memory (8x: about 1 GB). If the Mac cannot keep up, the whole game "
   "runs slower. On an M1 Pro: 30 fps holds up to 6x; with 60 fps, 3x is steady and 4x dips in heavy effects. "
   "Movies keep their own size. Also in the game: Options > Camera.",
   k_scale, N_SCALE, SCALE_UNKNOWN /* the display's best step: overlay_game_rows */, 0, 0, 0, 0, 0, get_scale, set_scale,
   0, 0, scale_row_update},
  {OV_GRAPHICS, 0, "Picture",
   "Chooses the shape of the picture. 4:3 is the Xbox's own; 16:9 and Screen show more at the sides.",
   "Screen takes this display's shape: no bars on a 16:10 Mac. Nothing is ever cut off.",
   "None. Wider than 16:9 stays 16:9.",
   k_screen, COUNT(k_screen), 1, 0, 0, "NFSU2_SCREEN", k_screen_v, apply_picture, 0, 0, 0, 0, 0},
  {OV_GRAPHICS, 0, "Show FPS",
   "Shows two numbers in a corner: the top one is the frames shown each second, the bottom one is the slowest frame of that second, in milliseconds.",
   "Small numbers with a thin dark outline, no box. At the Xbox's 30 pictures a second the slowest frame is about 33 ms; 60 pictures a second is about 17 ms.",
   "None. The top number is green at the game's own 30 and above, yellow below 29, red below 24. Cmd+Option+F also switches it.",
   k_off_on, COUNT(k_off_on), 0, 0, 0, "NFSU2_FPS_COUNTER", k_01, apply_fps_counter, 0, 0, 0, 0, 0},
  {OV_GRAPHICS, 0, "FPS Corner",
   "Chooses the corner of the screen where the two numbers are drawn.",
   "The numbers move to the top or bottom, left or right corner of the screen.",
   "None. It only matters while Show FPS is On.",
   k_fps_corner, COUNT(k_fps_corner), 0, 0, 0, "NFSU2_FPS_CORNER", k_fps_corner_v, apply_fps_corner, 0, 0, 0, 0, 0},
  {OV_GRAPHICS, 0, "FPS Size",
   "Chooses how big the two numbers are.",
   "Small is the least in the way. Large is easy to read from a distance.",
   "None. It only matters while Show FPS is On.",
   k_fps_size, COUNT(k_fps_size), 1, 0, 0, "NFSU2_FPS_SIZE", k_fps_size_v, apply_fps_size, 0, 0, 0, 0, 0},

  {OV_GRAPHICS, "Quality", "Anti-Aliasing",
   "Smooths the jagged edges of the picture.", "Cleaner edges on cars, buildings and menus.",
   "A little slower on older Macs.",
   k_off_on, COUNT(k_off_on), 1, 0, 0, 0, 0, 0, get_fxaa, set_fxaa, 0, 0, 0},
  {OV_GRAPHICS, 0, "Anisotropic Filtering",
   "Keeps roads and walls sharp when you see them at a slant.", "Clearer road markings far ahead.",
   "16x costs a little speed on older Macs.",
   k_aniso, COUNT(k_aniso), 4, 0, 0, 0, 0, 0, get_aniso, set_aniso, 0, 0, 0},
  {OV_GRAPHICS, 0, "Square Pixels",
   "Draws the picture on a grid of square dots instead of stretching the Xbox's 4:3 grid across the wide screen.",
   "A slightly sharper picture, most of all on thin upright lines. The scene itself does not change.",
   "A little slower at big scales.",
   k_off_on, COUNT(k_off_on), 1, 0, 0, 0, 0, 0, get_square, set_square, 0, 0, 0},
  {OV_GRAPHICS, 0, "Car Reflections",
   "Lets car paint and glass reflect the city around them.", "Shiny cars in races, the garage and the menus.",
   "A little slower when on.",
   k_off_on, COUNT(k_off_on), 1, 0, 0, 0, 0, 0, get_refl, set_refl, 0, 0, 0},
  {OV_GRAPHICS, 0, "Detail Distance",
   "Keeps the detailed models of buildings, trees, signs and cars on screen farther away. The game swaps to simpler models, "
   "or hides small things, when they look small on the Xbox's 640x480 screen.",
   "Fewer objects that change or pop in as you drive up to them. Original swaps at the Xbox's distances.",
   "A little more to draw: 6x and 8x keep far more detail and cost the most. The race itself does not change.",
   k_detail, COUNT(k_detail), 2, 0, 0, "NFSU2_DETAIL_DISTANCE", k_detail_v, apply_detail, 0, 0, 0, 0, 0},

  {OV_GRAPHICS, "Look", "Gamma",
   "Changes how bright the whole picture is.", "Original is the Xbox's look. Modern is brighter. Warm is yellower and darker.",
   "Movies and menus change too.",
   k_gamma, COUNT(k_gamma), 0, 0, 0, "NFSU2_GAMMA", k_gamma_v, apply_gamma, 0, 0, 0, 0, 0},
  {OV_GRAPHICS, 0, "Effects",
   "Adds a glow to bright lights.",
   "Races and the garage look softer. The 2D menus and movies do not change.",
   "Costs a little speed, mostly at big scales.",
   k_fx, COUNT(k_fx), 0, 0, 0, "NFSU2_EFFECTS", k_fx_v, apply_fx, 0, 0, 0, 0, 0},

  // Sound
  {OV_SOUND, 0, "Master Volume",
   "Sets how loud the whole game is.", "Music, engines and effects all change together.",
   "None. The game's own sliders in Options > Audio still work on top.",
   k_pct, COUNT(k_pct), 10, 0, 0, "NFSU2_VOLUME", k_pct_v, apply_volume, 0, 0, 0, 0, 0},

  // Tweaks: change the original game
  {OV_TWEAKS, 0, "60 fps",
   "Runs races at 60 pictures a second instead of the Xbox's 30, with a shorter game step.",
   "Smoother motion in races. Menus run at 60 either way.",
   "Experimental. Cars handle about 1 to 3 percent differently from the Xbox, so lap times can change. "
   "Changes at once in the menus; during a race, from the next race, so a race never changes half way.",
   k_off_on, COUNT(k_off_on), 0, 0, 1, "NFSU2_FPS60", k_01, apply_fps60, 0, 0, 0, 0, 0},

  // Controls (the diagram, the test and the key table come from the core)
  {OV_CONTROLS, 0, "Keyboard as Controller",
   "Lets the keyboard play the game like a controller.", "Arrows or WASD drive, and Enter, Esc and Space act as buttons.",
   "Always keeps it on next to a controller, as a second controller: player 2 can use the keyboard.",
   k_kbd, COUNT(k_kbd), 1, 0, 0, "NFSU2_KEYBOARD", k_kbd_v, apply_keyboard, 0, 0, 0, 0, 0},
};

// The folders the running game really uses: NFSU2_GAME_DIR (a test run, tools/play.sh, or what apple_player_setup() took from
// paths.ini) and XDG_DATA_HOME (the saves). Unset: the overlay's own paths.ini reading gives the same answer (logs always).
static void nfsu1_paths(OverlayPaths *out) {
  out->game = getenv("NFSU2_GAME_DIR");
  out->saves = getenv("XDG_DATA_HOME");
}
// stick_as_dpad 0: the Xbox console has sticks, the field does nothing here.
static const OverlayGameInfo g_info = {"NFS Underground", "Xbox", OV_PAD_XBOX, nfsu1_paths, 0};

// What each control does in the game (the manual's "Complete Controls", 2003) and its default keys. The keys are the ones
// the keyboard-as-controller always had (arrows, A/D, W/S, Enter, Esc, Space, Left Shift, Q/E, Tab, P, I/J/K/L), tied to the
// pad's positions: they act as that pad button, whatever the label here says. "|" separates several keys; Return is on A and
// Start, as it always was ("press START", select, pause). An axis lists its negative keys second (left, down on a Y that is up).
static const OverlayControl g_controls[] = {
  {XB_R, "Throttle", "W", nullptr},
  {XB_L, "Brake, reverse", "S", nullptr},
  {XB_A, "E-brake; select in menus", "Return|Keypad Enter", nullptr},
  {XB_B, "Nitrous; back in menus", "Escape|Backspace", nullptr},
  {XB_X, "Shift up", "Space", nullptr},
  {XB_Y, "Shift down; help in menus", "Left Shift", nullptr},
  {XB_BLACK, "Look back", "E", nullptr},
  {XB_WHITE, "Change camera", "Q", nullptr},
  {XB_START, "Pause", "P|Return|Keypad Enter", nullptr},
  {XB_BACK, "Reset car", "Tab", nullptr},
  {XB_UP, "Menus: highlight", "Up", nullptr},
  {XB_DOWN, "Menus: highlight", "Down", nullptr},
  {XB_LEFT, "Steer; menus", "Left", nullptr},
  {XB_RIGHT, "Steer; menus", "Right", nullptr},
  {XB_LSTICK_X, "Steer; menus", "Right|D", "Left|A"},
  {XB_LSTICK_Y, "Menus", "Up", "Down"},
  {XB_RSTICK_X, "Not used", "L", "J"},
  {XB_RSTICK_Y, "Not used", "I", "K"},
};

static const char *const g_about[] = {
  "Built on xboxrecomp (sp00nz, MIT), parts of xemu (LGPL-2.1) and nfsu1-sw (antoxa2584x). Thanks to nfsu2-ios"
  " (myUdav4iik) and NFSU2Deadware (LeoDeadware). Full credits: the README.",
  "Not affiliated with Electronic Arts or Microsoft. Build " NFSU2_PORT_COMMIT ", macOS arm64, Metal.",
  nullptr,
};

// Read every frame (a dynamic row that is always visible): each step's size and tier in its choice, and in "What you
// will see" the chosen step's size and tier and the best step for the display the window is on, or the smooth cap.
static int scale_row_update(void) {
  static std::string labels[N_SCALE], see;
  int dw = 0, dh = 0, lines = display_lines(&dw, &dh), chosen = get_scale();
  // the renderer's columns (nv2a_post.m): widened to the picture's live shape when Square Pixels is on and allowed
  const char *sq = std::getenv("NFSU2_SQUARE");
  g_widen = nfsu1_option_get(OPT_SQUARE) && !(sq && sq[0] == '0') ? xbox_video_aspect() * 0.75 : 1.0;
  g_rows[ROW_SCALE_AT].def = scale_default(true);   // Reset all: this display's step, at the default Picture
  for (int i = 0; i < N_SCALE; i++) {
    std::string tier = resolution_tier_short(scale_lines(i));
    labels[i] = std::string(k_scale_name[i]) + "  " + scale_size(i) + (tier.empty() ? "" : "  " + tier);
    k_scale[i] = labels[i].c_str();
  }
  if (chosen < 0 || chosen >= N_SCALE) chosen = 0;
  int best = scale_best(lines), fps60 = nfsu1_fps60_want == 1;
  int cap = scale_cap(fps60 ? GAME_SCALE_SMOOTH_MAX_60 : GAME_SCALE_SMOOTH_MAX);
  const char *rate = fps60 ? "smooth 60 fps races" : "smooth races";
  std::string name = k_scale_name[chosen];
  see = name + " = " + scale_size(chosen) + " (" + resolution_tier(scale_lines(chosen)) + ").";
  std::string disp = "this display (" + std::to_string(dw) + "\xC3\x97" + std::to_string(dh) + " pixels)";
  if (best < 0) {
    see += " The display size is unknown, so no step is marked as best.";
  } else if (cap >= 0 && best > cap) {                 // the display wants more than the Mac keeps smooth in a race
    std::string need = disp + " would need " + k_scale_name[best] + " to fill its " + std::to_string(lines) +
                       " lines, which drops frames in busy races.";
    if (chosen == cap) see += std::string(" This is the best step for ") + rate + ": " + need;
    else see += std::string(" Best for ") + rate + ": " + k_scale_name[cap] + "; " + need;
    if (chosen > cap) see += std::string(" Steps above ") + k_scale_name[cap] + " can drop frames there.";
  } else {
    std::string fills = scale_lines(best) >= lines ? "the smallest step that fills its " + std::to_string(lines) + " lines."
                                                   : "the highest step; the display has more lines.";
    if (chosen == best) see += " This is the best step for " + disp + ": " + fills;
    else see += " Best for " + disp + ": " + k_scale_name[best] + ", " + fills;
    if (chosen > best) see += " Steps above it only smooth edges, at a cost.";
  }
  g_rows[ROW_SCALE_AT].see = see.c_str();
  return 1;
}

namespace ov {
bool settings_save();   // overlay/core/overlay_core.h
}

extern "C" {
// The host's quit: settings.ini written once more (the overlay also writes it at each change).
void nfsu1_settings_flush(void) { ov::settings_save(); }

// Resolution Scale starts at the best step for the display the game opens on, no higher than the step measured smooth in
// a race at the game's own 30 fps (GAME_SCALE_SMOOTH_MAX), when the player has saved no scale (nfsu1x_options.txt; a
// saved one wins in nfsu1_options_game.c). The host reads the display before it loads the settings; an unknown display
// gets 2x. Reset all goes back to this step too.
const OverlayRow *overlay_game_rows(int *count) {
  g_rows[ROW_SCALE_AT].def = scale_default(true);
  *count = COUNT(g_rows);
  return g_rows;
}
// Asked by the game when it loads its options (its own thread, after the settings menu has read settings.ini): the
// saved Picture counts here.
int nfsu1_scale_first_run(void) { return scale_default(false); }
const OverlayGameInfo *overlay_game_info(void) { return &g_info; }
const OverlayControl *overlay_game_controls(int *count) { *count = COUNT(g_controls); return g_controls; }
const char *const *overlay_game_about(void) { return g_about; }
}
