// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The porting kit authors
//
// overlay_options.h: what a port's table gives the overlay (spec: docs/settings-overlay.md, section 7).
// The port writes <game>_options.cpp with these four functions; example_options.cpp is the model.
#ifndef OVERLAY_OPTIONS_H
#define OVERLAY_OPTIONS_H

#ifdef __cplusplus
extern "C" {
#endif

/* The prefix of the test variables (<PREFIX>_OVERLAY_SCRIPT, _PAD, _SHOT, _PLAYER_DIR). new_port.sh fills it in. */
#ifndef OVERLAY_PREFIX
#define OVERLAY_PREFIX "@PREFIX@"
#endif

enum { OV_GRAPHICS, OV_SOUND, OV_CONTROLS, OV_TWEAKS, OV_OTHER, OV_SECTION_COUNT };
enum { OV_PAD_PS, OV_PAD_XBOX, OV_PAD_X360, OV_PAD_KEYBOARD };

typedef struct OverlayRow {
  int section;                 /* OV_GRAPHICS, OV_SOUND, OV_CONTROLS, OV_TWEAKS, OV_OTHER */
  const char *group;           /* group title shown above this row when it changes, or NULL */
  const char *label;
  const char *what, *see, *risk;          /* the three help parts, plain words, all required */
  const char *const *choices; int n; int def;
  int restart;                 /* 1: read at start; shows "restart" while it differs from the running value */
  int tweak;                   /* 1: changes the original game; shows "changes game" (Tweaks rows) */
  const char *key;             /* settings.ini key (also the environment variable), or NULL for a game-owned row */
  const char *const *values;   /* settings.ini value per choice */
  void (*apply)(int choice, int at_start);
  int  (*get)(void); void (*set)(int choice);   /* game-owned row */
  void (*action)(void); const char *action_label; /* action row */
  int  (*visible)(void);       /* NULL = always; else hide the row when 0 */
} OverlayRow;

typedef struct OverlayGameInfo {
  const char *title, *platform;
  int pad;                     /* OV_PAD_PS, OV_PAD_XBOX, OV_PAD_X360, OV_PAD_KEYBOARD */
} OverlayGameInfo;

/* Key names are SDL_GetScancodeName names: the physical key (QWERTY position), the same on every keyboard layout. */
/* One line of the controls table: a control of the source console (input_map.h), what it does here, its default key. */
typedef struct OverlayControl {
  int console_control;
  const char *function;
  const char *default_key;     /* SDL key names, "|" between several: "W", "Return|Keypad Enter". An axis: the positive keys */
  const char *default_key_neg; /* an axis only: the negative keys ("Left|A"). NULL for a button */
} OverlayControl;

const OverlayRow      *overlay_game_rows(int *count);
const OverlayGameInfo *overlay_game_info(void);
const OverlayControl  *overlay_game_controls(int *count);
const char *const     *overlay_game_about(void);   /* extra About lines, NULL-terminated, or NULL */

#ifdef __cplusplus
}
#endif

#endif
