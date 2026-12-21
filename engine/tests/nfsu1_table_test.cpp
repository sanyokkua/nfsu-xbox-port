// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The NFS Underground (Xbox) port authors
//
// The port's overlay table follows the rules of the porting kit's docs/settings-overlay.md: every row has its three
// help parts, keyed rows have values, keys and default keys are used once, only "60 fps" sits in Tweaks, and the whole
// menu draws with it. The game's own functions are stubbed here.
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <set>
#include <vector>
#include <string>
#include <unistd.h>

#include "../../overlay/core/overlay_core.h"
#include "../../overlay/tests/null_draw.h"
#include "../../overlay/tests/test.h"

using namespace ov;

static int g_opt[8], g_reload, g_volume_set;
extern "C" {
static int g_scale_sets;   // nfsu1_option_set(OPT_SCALE) calls: each one saves the scale in nfsu1x_options.txt
int nfsu1_option_get(int which) { return g_opt[which]; }
void nfsu1_option_set(int which, int choice) { g_opt[which] = choice; g_scale_sets += which == 1; }
void nfsu1_settings_flush(void);   // nfsu1_options.cpp: the quit-time save
void nv2a_mtl_post_reload(void) { g_reload++; }
void xa2_set_master_volume(float) { g_volume_set++; }
volatile int nv2a_mtl_fps_overlay, nv2a_mtl_fps_corner, nv2a_mtl_fps_size;
volatile float nfsu1_detail_distance = -1.0f;
volatile int nfsu1_fps60_want = -1;
static std::string g_picture;
void nfsu1_picture_set(const char *screen) { g_picture = screen; }
static double g_aspect = 16.0 / 9.0;
double xbox_video_aspect(void) { return g_aspect; }
}

// The display the game opens on (the host's native pixels); 0 = unknown, as before the host has read it.
static int g_disp_w, g_disp_h;
int overlay_host_display_pixels(int *w, int *h) {
  if (!g_disp_w || !g_disp_h) return 0;
  *w = g_disp_w; *h = g_disp_h;
  return 1;
}
extern "C" int nfsu1_scale_first_run(void);

static bool filled(const char *s) { return s && *s; }
static bool has(const char *s, const char *part) { return s && std::strstr(s, part) != nullptr; }
static const OverlayRow *find(const char *label) {
  int n = 0;
  const OverlayRow *rows = overlay_game_rows(&n);
  for (int i = 0; i < n; i++)
    if (!std::strcmp(rows[i].label, label)) return &rows[i];
  return nullptr;
}

// The kit's order rule: the original, lowest or off choice on the left, rising to the right.
#define CHECK_MSG_ORDER(r) do { const char *why = row_order_problem(&(r)); \
    if (why) std::fprintf(stderr, "order: %s: %s\n", (r).label, why); CHECK(why == nullptr); } while (0)

int main() {
  char tmpl[] = "/tmp/nfsu1_table_test_XXXXXX";
  if (!mkdtemp(tmpl)) return 2;
  setenv("HOME", tmpl, 1);
  unsetenv("NFSU1_PLAYER_DIR");   // the player folder under the test's HOME, never a real one (it removes settings.ini)
  unsetenv("NFSU2_FPS60");
  unsetenv("NFSU2_FPS_CAP");
  {   // an old settings.ini that asked for 60 fps, before the step lock: it must not turn the tweak on
    std::string dir = std::string(tmpl) + "/Library/Application Support/NFS Underground/player";
    CHECK(system(("mkdir -p '" + dir + "'").c_str()) == 0);
    FILE *f = std::fopen((dir + "/settings.ini").c_str(), "w");
    CHECK(f != nullptr);
    if (f) { std::fputs("fps=60\nNFSU2_FPS_CAP=60\n", f); std::fclose(f); }
  }
  core_load();
  core_init(0);

  int n = 0;
  const OverlayRow *rows = overlay_game_rows(&n);
  std::set<std::string> keys, labels;
  std::set<int> sections;
  for (int i = 0; i < n; i++) {
    const OverlayRow &r = rows[i];
    sections.insert(r.section);
    CHECK(filled(r.label) && filled(r.what) && filled(r.see) && filled(r.risk));
    CHECK(labels.insert(r.label).second);
    // only the 60 fps row changes the original game, and it is off by default
    CHECK((r.tweak != 0) == (r.section == OV_TWEAKS));
    CHECK(!r.tweak || (!std::strcmp(r.label, "60 fps") && r.def == 0));
    CHECK(r.choices && r.n > 0 && r.def >= 0 && r.def < r.n);
    for (int c = 0; c < r.n; c++) CHECK(filled(r.choices[c]));
    CHECK_MSG_ORDER(r);
    if (r.key) {
      CHECK(std::strncmp(r.key, "NFSU2_", 6) == 0 && r.values);
      CHECK(keys.insert(r.key).second);
      for (int c = 0; c < r.n; c++) CHECK(filled(r.values[c]));
    } else {
      CHECK(r.get && r.set);
    }
  }
  CHECK(n == 16);
  CHECK(sections.count(OV_GRAPHICS) && sections.count(OV_SOUND) && sections.count(OV_CONTROLS) && !sections.count(OV_OTHER));   // Other: the core's own rows
  CHECK(sections.count(OV_TWEAKS));

  int nc = 0;
  const OverlayControl *controls = overlay_game_controls(&nc);
  std::set<int> used;
  CHECK(nc == 18);
  for (int i = 0; i < nc; i++) {
    CHECK(controls[i].console_control >= 0 && controls[i].console_control < XB_COUNT);
    CHECK(filled(controls[i].function) && filled(controls[i].default_key));
    CHECK(used.insert(controls[i].console_control).second);
    // one key can sit on several controls (Return is A and Start); within a control no key twice
    const InputMap &m = core().map;
    for (const auto *l : {&m.key[controls[i].console_control], &m.key_neg[controls[i].console_control]})
      CHECK(std::set<std::string>(l->begin(), l->end()).size() == l->size());
    CHECK((controls[i].default_key_neg != nullptr) == control_is_axis(CONSOLE_XBOX, controls[i].console_control));
  }
  CHECK(input_map_keys_text(core().map.key[XB_A]) == "Return|Keypad Enter");
  CHECK(input_map_keys_text(core().map.key[XB_START]) == "P|Return|Keypad Enter");
  CHECK(std::string(overlay_game_info()->title) == "NFS Underground" && overlay_game_info()->pad == OV_PAD_XBOX);

  // rows do what they say
  const OverlayRow *fx = find("Effects");
  CHECK(fx != nullptr);
  CHECK(fx->def == 0 && std::string(fx->values[fx->def]) == "off");   // the default is the original look
  CHECK(fx->n == 2);                                        // Off, Bloom: Bloom + AO was removed (PORTING "Backport from NFS Underground 2")
  row_choose(fx, 1);
  CHECK(std::string(getenv("NFSU2_AO")) == "0" && std::string(getenv("NFSU2_EFFECTS")) == "bloom" && g_reload == 1);
  row_choose(fx, 0);
  CHECK(std::string(getenv("NFSU2_AO")) == "0" && std::string(getenv("NFSU2_BLOOM")) == "0" && std::string(getenv("NFSU2_EFFECTS")) == "off");
  row_choose(fx, 1);
  CHECK(std::string(getenv("NFSU2_AO")) == "0" && std::string(getenv("NFSU2_BLOOM")) == "0.35");
  CHECK(find("Frame Rate") == nullptr);                     // the races always run at the Xbox's 30
  const OverlayRow *fps60 = find("60 fps");
  CHECK(fps60 != nullptr && !fps60->restart && std::string(fps60->key) == "NFSU2_FPS60");
  row_choose(fps60, 1);
  CHECK(nfsu1_fps60_want == 1);                             // live: the step lock takes it outside a race
  row_choose(fps60, 0);
  CHECK(nfsu1_fps60_want == 0);
  CHECK(std::string(getenv("NFSU2_FPS60")) == "0");        // the old fps=60 left it off
  CHECK(getenv("NFSU2_FPS_CAP") == nullptr);                // and the old key is not passed on
  row_choose(find("Gamma"), 1);
  CHECK(std::string(getenv("NFSU2_GAMMA")) == "modern" && g_reload == 4);
  {   // detail distance: Original first, live (the hook reads the value each call), 4x by default
    const OverlayRow *dd = find("Detail Distance");
    CHECK(dd && !dd->restart && !dd->tweak && dd->n == 5 && std::string(dd->choices[0]) == "Original");
    CHECK(std::string(dd->choices[4]) == "8x" && std::string(dd->values[4]) == "8" && dd->def == 2);
    CHECK(std::string(dd->key) == "NFSU2_DETAIL_DISTANCE" && std::string(dd->values[2]) == "4");
    row_choose(dd, 0);
    CHECK(nfsu1_detail_distance == 1.0f && std::string(getenv("NFSU2_DETAIL_DISTANCE")) == "1");
    row_choose(dd, 4);
    CHECK(nfsu1_detail_distance == 8.0f);
    row_choose(dd, 2);
    CHECK(nfsu1_detail_distance == 4.0f);
  }
  row_choose(find("Show FPS"), 1);
  CHECK(nv2a_mtl_fps_overlay == 1);
  {   // the counter's corner and size: rising order, the old look (top left) first, Medium by default and Large = the old size
    const OverlayRow *corner = find("FPS Corner"), *size = find("FPS Size");
    CHECK(corner && size && corner->def == 0 && std::string(size->choices[size->def]) == "Medium");
    CHECK(size->n == 3 && std::string(size->choices[0]) == "Small" && std::string(size->choices[2]) == "Large");
    CHECK(corner->n == 4 && std::string(corner->choices[0]) == "Top left");
    for (int i = 0; i < corner->n; i++) { row_choose(corner, i); CHECK(nv2a_mtl_fps_corner == i); }
    for (int i = 0; i < size->n; i++) { row_choose(size, i); CHECK(nv2a_mtl_fps_size == i); }
    CHECK(std::string(getenv("NFSU2_FPS_CORNER")) == "bottom_right" && std::string(getenv("NFSU2_FPS_SIZE")) == "large");
    row_choose(corner, 0); row_choose(size, 1);
    // the help explains both numbers
    const OverlayRow *fps = find("Show FPS");
    CHECK(std::string(fps->what).find("frames") != std::string::npos && std::string(fps->what).find("milliseconds") != std::string::npos);
  }
  row_choose(find("Master Volume"), 3);
  CHECK(std::string(getenv("NFSU2_VOLUME")) == "30" && g_volume_set >= 1);
  row_choose(find("Resolution Scale"), 2);
  CHECK(g_opt[1] == 2);                                    // OPT_SCALE
  CHECK(!find("Picture")->restart);                         // live: the host reshapes the picture at once
  row_choose(find("Picture"), 2);
  CHECK(std::string(getenv("NFSU2_SCREEN")) == "screen" && g_picture == "screen");
  row_choose(find("Picture"), 0);
  CHECK(std::string(getenv("NFSU2_SCREEN")) == "4:3" && g_picture == "4:3");
  const OverlayRow *kb = find("Keyboard as Controller");
  CHECK(std::string(kb->values[kb->def]) == "1");          // the default stays "Without a controller"
  row_choose(kb, 2);
  CHECK(std::string(getenv("NFSU2_KEYBOARD")) == "2" && core().map.keys_mode == KEYS_ALWAYS);
  row_choose(kb, 0);
  CHECK(std::string(getenv("NFSU2_KEYBOARD")) == "0" && core().map.keys_mode == KEYS_OFF);
  row_choose(kb, 1);
  CHECK(std::string(getenv("NFSU2_KEYBOARD")) == "1" && core().map.keys_mode == KEYS_NO_PAD);

  // The defaults, one by one (docs/settings-audit.md): the Xbox's own value where the game had the setting, otherwise the
  // port's choice. The game-owned rows must also name the game's own defaults (nfsu1_options_test).
  static const char *const defaults[][2] = {
    {"Display mode", "Full Screen"}, {"Resolution Scale", GAME_SCALE_SMOOTH_MAX == 1 ? "1x" : "2x"}, {"Picture", "16:9"}, {"Show FPS", "Off"}, {"FPS Corner", "Top left"}, {"FPS Size", "Medium"},
    {"Anti-Aliasing", "On"}, {"Anisotropic Filtering", "16x"}, {"Square Pixels", "On"}, {"Car Reflections", "On"},
    {"Detail Distance", "4x"},
    {"Gamma", "Original"}, {"Effects", "Off"}, {"Master Volume", "100%"}, {"60 fps", "Off"},
    {"Keyboard as Controller", "Without a controller"}};
  for (const auto &d : defaults) {
    const OverlayRow *r = find(d[0]);
    CHECK(r != nullptr && std::string(r->choices[r->def]) == d[1]);
  }

  // Resolution Scale starts at the best step for the display the game opens on (480 lines; Picture 16:9 before the
  // settings load), no higher than the step measured smooth in a race at 30 fps (GAME_SCALE_SMOOTH_MAX); 2x when the
  // display is unknown. The game reads the same step (nfsu1_scale_first_run) when nfsu1x_options.txt has no scale.
  {
    static const char *const names[] = {"1x", "1.5x", "2x", "2.5x", "3x", "4x", "5x", "6x", "7x", "8x"};
    static const int pct[] = {100, 150, 200, 250, 300, 400, 500, 600, 700, 800};
    int cap = -1;
    for (int i = 9; GAME_SCALE_SMOOTH_MAX > 0 && i >= 0 && cap < 0; i--)
      if (pct[i] <= GAME_SCALE_SMOOTH_MAX * 100) cap = i;
    auto capped = [cap](int c) { return cap >= 0 && c > cap ? cap : c; };
    unsetenv("NFSU2_SCREEN");
    const OverlayRow *rs = find("Resolution Scale");
    CHECK(rs->n == 10 && rs->def == capped(2) && nfsu1_scale_first_run() == rs->def);          // unknown: 2x
    g_disp_w = 3456; g_disp_h = 2234;                                                          // MacBook Pro 16"
    rs = find("Resolution Scale");
    CHECK(rs->def == capped(6) && nfsu1_scale_first_run() == rs->def);                         // 1944 lines: 5x
    g_disp_w = 2560; g_disp_h = 1440;
    CHECK(find("Resolution Scale")->def == capped(4));                                         // 3x
    g_disp_w = 1920; g_disp_h = 1080;
    CHECK(find("Resolution Scale")->def == capped(3));                                         // 2.5x: 1200 lines
    g_disp_w = 1680; g_disp_h = 1050;
    CHECK(find("Resolution Scale")->def == capped(2));                                         // 16:9: 945 lines: 2x
    setenv("NFSU2_SCREEN", "4:3", 1);
    CHECK(find("Resolution Scale")->def == capped(2));         // the row's default (Reset all) is at the default Picture
    CHECK(nfsu1_scale_first_run() == capped(3));               // the game's first run reads the saved one: 1050 lines: 2.5x
    unsetenv("NFSU2_SCREEN");
    // each choice names its size and tier; the help names the chosen step's and the best one for the display
    g_disp_w = 2560; g_disp_h = 1440;
    rs = find("Resolution Scale");
    g_opt[1] = 4;                                                                              // 3x
    CHECK(rs->visible && rs->visible() == 1);
    CHECK(std::string(rs->choices[0]) == "1x  640\xC3\x97" "480  SD");
    CHECK(std::string(rs->choices[1]) == "1.5x  960\xC3\x97" "720  HD");
    CHECK(std::string(rs->choices[4]) == "3x  1920\xC3\x97" "1440  2K");
    CHECK(std::string(rs->choices[5]) == "4x  2560\xC3\x97" "1920  2K");
    CHECK(std::string(rs->choices[9]) == "8x  5120\xC3\x97" "3840  4K");
    g_opt[4] = 1;                                                                              // Square Pixels: 16:9 columns
    rs->visible();
    CHECK(std::string(rs->choices[0]) == "1x  853\xC3\x97" "480  SD" && std::string(rs->choices[2]) == "2x  1707\xC3\x97" "960  HD");
    g_aspect = 4.0 / 3.0;                                                                      // the renderer's shape
    rs->visible();
    CHECK(std::string(rs->choices[0]) == "1x  640\xC3\x97" "480  SD");
    g_aspect = 16.0 / 9.0;
    setenv("NFSU2_SQUARE", "0", 1);                                                            // not allowed: 4:3 columns
    rs->visible();
    CHECK(std::string(rs->choices[0]) == "1x  640\xC3\x97" "480  SD");
    unsetenv("NFSU2_SQUARE");
    g_opt[4] = 0;
    rs->visible();
    CHECK(has(rs->see, "3x = 1920\xC3\x97" "1440 (2K QHD 1440p).") && has(rs->see, "This is the best step for this display"));
    g_opt[1] = 3;                                                                              // 2.5x
    rs->visible();
    CHECK(has(rs->see, "2.5x = 1600\xC3\x97" "1200 (Full HD 1080p).") && has(rs->see, "Best for this display (2560\xC3\x97" "1440 pixels): 3x"));
    g_opt[1] = 7;                                                                              // 6x
    rs->visible();
    CHECK(has(rs->see, "Steps above it only smooth edges"));
    g_disp_w = 7680; g_disp_h = 4320;                                                          // an 8K display
    g_opt[1] = 9;
    rs->visible();
    if (cap >= 0 && cap < 9)
      CHECK(has(rs->see, "would need 8x (the highest step) for its 4320 lines") &&   // 8x draws 3840: it cannot fill 4320
            has(rs->see, (std::string("Steps above ") + names[cap]).c_str()));
    else
      CHECK(has(rs->see, "This is the best step for this display"));
    g_disp_w = g_disp_h = 0;
    rs->visible();
    CHECK(has(rs->see, "The display size is unknown"));
    g_opt[1] = 0;
    (void)names;
  }

  // every section draws with every row focused
  RecordingDraw d;
  menu_open(); core().zone = ZONE_ROWS;   // the menu opens on the sections column; the help shows for a focused row
  CHECK((int)visible_sections().size() == 5);
  for (int s : visible_sections()) {
    core().sec = s;
    for (int i = 0; i < (int)items(s).size(); i++) {
      core().item = i;
      d.clear();
      draw_menu(d, 1280, 720);
      CHECK(d.shapes > 10 && d.clips == 0 && d.has_text("What it does"));
    }
  }
  // every help text shows to its last word (the strip grows to fit; it used to drop lines past the fourth)
  for (float w : {960.0f, 1280.0f, 3456.0f}) {
    float h = w == 960.0f ? 720.0f : w == 3456.0f ? 2234.0f : 720.0f;
    for (int s : visible_sections()) {
      core().sec = s;
      for (int i = 0; i < (int)items(s).size(); i++) {
        const OverlayRow *r = items(s)[i].row;
        if (!r || items(s)[i].pad) continue;
        core().item = i; core().zone = ZONE_ROWS;
        d.clear(); draw_menu(d, w, h);
        for (const char *t : {r->what, r->see, r->risk}) {
          std::string text = t ? t : "", last = text.substr(text.find_last_of(' ') + 1);
          if (!d.has_text_containing(last.c_str()))
            std::fprintf(stderr, "help cut: %s at %gx%g: \"%s\"\n", r->label, w, h, last.c_str());
          CHECK(d.has_text_containing(last.c_str()));
        }
      }
    }
  }
  // the focused row (and every line of the 18-line key table) is inside the rows area, which ends above the help panel,
  // at several window shapes: the owner could not see the last rows of Graphics and Controls
  for (float w : {960.0f, 1280.0f, 2560.0f, 3456.0f}) {
    float h = w == 960.0f ? 720.0f : w == 3456.0f ? 2234.0f : w * 9 / 16;
    for (int s : visible_sections()) {
      core().sec = s;
      for (int i = 0; i < (int)items(s).size(); i++)
        for (int m = 0; m < (items(s)[i].pad ? core().ncontrols : 1); m++) {
          core().item = i; core().mapi = m; core().zone = ZONE_ROWS; core().follow = true;
          d.clear();
          draw_menu(d, w, h);
          CHECK(core().view_bottom <= core().help_top + 0.01f);
          CHECK(core().focus_valid && core().focus_top >= core().view_top - 0.5f && core().focus_bottom <= core().view_bottom + 0.5f);
        }
    }
  }
  // Two starts with nothing changed store nothing (overlay_core: only the player's choices that differ from the
  // defaults): no line in settings.ini, and the game's own Resolution Scale is never set, so nfsu1x_options.txt gets no
  // scale and the step follows the next display (HP1 3x, the first-run scale frozen by a quit-time save).
  {
    extern char **environ;
    std::vector<std::string> set_by_test;
    for (char **e = environ; *e; e++) {
      std::string kv = *e;
      if (kv.rfind("NFSU2_", 0) == 0 || kv.rfind("RECOMP_", 0) == 0) set_by_test.push_back(kv.substr(0, kv.find('=')));
    }
    for (const auto &k : set_by_test) unsetenv(k.c_str());
    std::string ini = settings_path();
    std::remove(ini.c_str());
    auto text = [&ini] {
      std::string t;
      if (FILE *f = std::fopen(ini.c_str(), "r")) { char b[8192]; size_t n = std::fread(b, 1, sizeof b, f); t.assign(b, n); std::fclose(f); }
      return t;
    };
    for (int start = 0; start < 2; start++) {
      int sets = g_scale_sets;
      core_load();
      nfsu1_settings_flush();
      CHECK(g_scale_sets == sets);
      std::string t = text();
      CHECK(!t.empty() && t.find("SCALE") == std::string::npos && t.find("NFSU2_") == std::string::npos);
    }
    const OverlayRow *gamma = find("Gamma");
    row_choose(gamma, 1);                                    // a choice is stored, and set back it goes again
    CHECK(text().find("NFSU2_GAMMA=modern") != std::string::npos);
    row_choose(gamma, 0);
    CHECK(text().find("NFSU2_GAMMA") == std::string::npos);
  }
  return TEST_RESULT();
}
