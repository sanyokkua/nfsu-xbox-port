// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The NFS Underground (Xbox) port authors
//
// NFS Underground: its part of games/common/tests/table_test.cpp.

// Picture defaults to 16:9: the shape the port's own wide view and HUD were made and checked for (docs/PORTING.md).
static const char *const kPictureDefault = "fit";

// The game's own functions that the options table calls, stubbed.
static int g_opt[8], g_scale_sets;   // nfsu1_option_set(1, ..) calls: each one saves the scale in nfsu1x_options.txt
static double g_aspect = 16.0 / 9.0;
extern "C" {
int nfsu1_option_get(int which) { return g_opt[which]; }
void nfsu1_option_set(int which, int choice) {
  g_opt[which] = choice;
  g_scale_sets += which == 1;
  if (which == 4) nv2a_vk_square = choice;   // as options_game.c does
}
int nfsu1_scale_first_run(void);
volatile float nfsu1_detail_distance = -1.0f;
double xbox_video_aspect(void) { return g_aspect; }
}
static bool has(const char *s, const char *part) { return s && std::strstr(s, part) != nullptr; }

static void game_table_checks(const OverlayRow *rows) {
  g_disp_w = g_disp_h = 0;                                  // the display is unknown until a check sets it
  int n = 0;
  overlay_game_rows(&n);
  std::set<int> sections;
  for (int i = 0; i < n; i++) {
    sections.insert(rows[i].section);
    CHECK((rows[i].tweak != 0) == (rows[i].section == OV_TWEAKS));
    CHECK(rows[i].key || (rows[i].get && rows[i].set));       // a row of the game's own Options > Camera has no key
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
    // within a control no key twice
    const InputMap &m = core().map;
    for (const auto *l : {&m.key[controls[i].console_control], &m.key_neg[controls[i].console_control]})
      CHECK(std::set<std::string>(l->begin(), l->end()).size() == l->size());
    CHECK((controls[i].default_key_neg != nullptr) == control_is_axis(CONSOLE_XBOX, controls[i].console_control));
  }
  CHECK(input_map_keys_text(core().map.key[XB_A]) == "Return|Keypad Enter");
  CHECK(input_map_keys_text(core().map.key[XB_START]) == "P");   // Enter is A only: on both, one press selected and paused
  CHECK(std::string(overlay_game_info()->title) == "NFS Underground" && overlay_game_info()->pad == OV_PAD_XBOX);

  // rows do what they say
  const OverlayRow *fx = find("Effects");
  CHECK(fx != nullptr);
  CHECK(fx->def == 0 && std::string(fx->values[fx->def]) == "off");   // the default is the original look
  CHECK(fx->n == 2);                                        // Off, Bloom: Bloom + AO was removed (PORTING "Backport from NFS Underground 2")
  row_choose(fx, 1);
  CHECK(std::string(getenv("RECOMP_AO")) == "0" && std::string(getenv("RECOMP_EFFECTS")) == "bloom");
  row_choose(fx, 0);
  CHECK(std::string(getenv("RECOMP_AO")) == "0" && std::string(getenv("RECOMP_BLOOM")) == "0" && std::string(getenv("RECOMP_EFFECTS")) == "off");
  row_choose(fx, 1);
  CHECK(std::string(getenv("RECOMP_AO")) == "0" && std::string(getenv("RECOMP_BLOOM")) == "0.35");
  CHECK(find("Frame Rate") == nullptr);                     // the races always run at the Xbox's 30
  const OverlayRow *fps60 = find("60 fps");
  CHECK(fps60 != nullptr && !fps60->restart && std::string(fps60->key) == "NFSU1_FPS60");
  row_choose(fps60, 1);
  CHECK(sl_fps60_want == 1);                             // live: the step lock takes it outside a race
  row_choose(fps60, 0);
  CHECK(sl_fps60_want == 0);
  CHECK(std::string(getenv("NFSU1_FPS60")) == "0");
  row_choose(find("Gamma"), 1);
  CHECK(std::string(getenv("RECOMP_GAMMA")) == "modern");
  {   // detail distance: Original first, live (the hook reads the value each call), 4x by default
    const OverlayRow *dd = find("Detail Distance");
    CHECK(dd && !dd->restart && !dd->tweak && dd->n == 5 && std::string(dd->choices[0]) == "Original");
    CHECK(std::string(dd->choices[4]) == "8x" && std::string(dd->values[4]) == "8" && dd->def == 2);
    CHECK(std::string(dd->key) == "NFSU1_DETAIL_DISTANCE" && std::string(dd->values[2]) == "4");
    row_choose(dd, 0);
    CHECK(nfsu1_detail_distance == 1.0f && std::string(getenv("NFSU1_DETAIL_DISTANCE")) == "1");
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
    CHECK(std::string(getenv("RECOMP_FPS_CORNER")) == "bottom_right" && std::string(getenv("RECOMP_FPS_SIZE")) == "large");
    row_choose(corner, 0); row_choose(size, 1);
    // the help explains both numbers
    const OverlayRow *fps = find("Show FPS");
    CHECK(std::string(fps->what).find("frames") != std::string::npos && std::string(fps->what).find("milliseconds") != std::string::npos);
  }
  row_choose(find("Master Volume"), 3);
  CHECK(std::string(getenv("RECOMP_VOLUME")) == "30");
  row_choose(find("Resolution Scale"), 2);
  CHECK(g_opt[1] == 2);                                    // OPT_SCALE
  CHECK(!find("Picture")->restart);                         // live: the host reshapes the picture at once
  row_choose(find("Picture"), 2);
  CHECK(std::string(getenv("RECOMP_SCREEN")) == "screen" && g_picture == "screen");
  row_choose(find("Picture"), 0);
  CHECK(std::string(getenv("RECOMP_SCREEN")) == "4:3" && g_picture == "4:3");
  const OverlayRow *kb = find("Keyboard as Controller");
  CHECK(std::string(kb->values[kb->def]) == "1");          // the default stays "Without a controller"
  row_choose(kb, 2);
  CHECK(std::string(getenv("RECOMP_KEYBOARD")) == "2" && core().map.keys_mode == KEYS_ALWAYS);
  row_choose(kb, 0);
  CHECK(std::string(getenv("RECOMP_KEYBOARD")) == "0" && core().map.keys_mode == KEYS_OFF);
  row_choose(kb, 1);
  CHECK(std::string(getenv("RECOMP_KEYBOARD")) == "1" && core().map.keys_mode == KEYS_NO_PAD);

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
    CHECK(r != nullptr && std::string(r->choices[r->def]).rfind(d[1], 0) == 0);   // Resolution Scale's names its size too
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
    unsetenv("RECOMP_SCREEN");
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
    setenv("RECOMP_SCREEN", "4:3", 1);
    CHECK(find("Resolution Scale")->def == capped(2));         // the row's default (Reset all) is at the default Picture
    CHECK(nfsu1_scale_first_run() == capped(3));               // the game's first run reads the saved one: 1050 lines: 2.5x
    unsetenv("RECOMP_SCREEN");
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

  // Two starts with nothing changed store nothing (overlay_core: only the player's choices that differ from the
  // defaults): no line in settings.ini, and the game's own Resolution Scale is never set, so nfsu1x_options.txt gets no
  // scale and the step follows the next display (HP1 3x, the first-run scale frozen by a quit-time save).
  {
    extern char **environ;
    std::vector<std::string> set_by_test;
    for (char **e = environ; *e; e++) {
      std::string kv = *e;
      if (kv.rfind("RECOMP_", 0) == 0 || kv.rfind("NFSU1_", 0) == 0) set_by_test.push_back(kv.substr(0, kv.find('=')));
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
      game_settings_flush();
      CHECK(g_scale_sets == sets);
      std::string t = text();
      CHECK(!t.empty() && t.find("SCALE") == std::string::npos && t.find("RECOMP_") == std::string::npos && t.find("NFSU1_") == std::string::npos);
    }
    const OverlayRow *gamma = find("Gamma");
    row_choose(gamma, 1);                                    // a choice is stored, and set back it goes again
    CHECK(text().find("RECOMP_GAMMA=modern") != std::string::npos);
    row_choose(gamma, 0);
    CHECK(text().find("RECOMP_GAMMA") == std::string::npos);
  }
}
