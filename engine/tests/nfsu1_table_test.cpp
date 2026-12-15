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
#include <string>
#include <unistd.h>

#include "../../overlay/core/overlay_core.h"
#include "../../overlay/tests/null_draw.h"
#include "../../overlay/tests/test.h"

using namespace ov;

static int g_opt[8], g_reload, g_volume_set;
extern "C" {
int nfsu1_option_get(int which) { return g_opt[which]; }
void nfsu1_option_set(int which, int choice) { g_opt[which] = choice; }
void nv2a_mtl_post_reload(void) { g_reload++; }
void xa2_set_master_volume(float) { g_volume_set++; }
volatile int nv2a_mtl_fps_overlay;
}

static bool filled(const char *s) { return s && *s; }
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
  CHECK(n == 13);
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
  row_choose(fx, 2);
  CHECK(std::string(getenv("NFSU2_AO")) == "1" && std::string(getenv("NFSU2_EFFECTS")) == "ssao" && g_reload == 1);
  row_choose(fx, 0);
  CHECK(std::string(getenv("NFSU2_AO")) == "0" && std::string(getenv("NFSU2_BLOOM")) == "0" && std::string(getenv("NFSU2_EFFECTS")) == "off");
  row_choose(fx, 1);
  CHECK(std::string(getenv("NFSU2_AO")) == "0" && std::string(getenv("NFSU2_BLOOM")) == "0.35");
  CHECK(find("Frame Rate") == nullptr);                     // the races always run at the Xbox's 30
  const OverlayRow *fps60 = find("60 fps");
  CHECK(fps60 != nullptr && fps60->restart && std::string(fps60->key) == "NFSU2_FPS60");
  CHECK(std::string(getenv("NFSU2_FPS60")) == "0");        // the old fps=60 left it off
  CHECK(getenv("NFSU2_FPS_CAP") == nullptr);                // and the old key is not passed on
  row_choose(find("Gamma"), 1);
  CHECK(std::string(getenv("NFSU2_GAMMA")) == "modern" && g_reload == 4);
  row_choose(find("Show FPS"), 1);
  CHECK(nv2a_mtl_fps_overlay == 1);
  row_choose(find("Master Volume"), 3);
  CHECK(std::string(getenv("NFSU2_VOLUME")) == "30" && g_volume_set >= 1);
  row_choose(find("Resolution Scale"), 2);
  CHECK(g_opt[1] == 2);                                    // OPT_SCALE
  row_choose(find("Picture"), 1);
  CHECK(std::string(getenv("NFSU2_SCREEN")) == "crop");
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
    {"Display mode", "Full Screen"}, {"Resolution Scale", "4x"}, {"Picture", "Fit"}, {"Show FPS", "Off"},
    {"Anti-Aliasing", "On"}, {"Anisotropic Filtering", "16x"}, {"Square Pixels", "On"}, {"Car Reflections", "On"},
    {"Gamma", "Original"}, {"Effects", "Off"}, {"Master Volume", "100%"}, {"60 fps", "Off"},
    {"Keyboard as Controller", "Without a controller"}};
  for (const auto &d : defaults) {
    const OverlayRow *r = find(d[0]);
    CHECK(r != nullptr && std::string(r->choices[r->def]) == d[1]);
  }

  // every section draws with every row focused
  RecordingDraw d;
  menu_open();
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
  return TEST_RESULT();
}
