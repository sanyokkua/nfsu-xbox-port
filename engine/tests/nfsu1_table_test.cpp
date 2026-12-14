// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The NFS Underground (Xbox) port authors
//
// The port's overlay table follows the rules of the porting kit's docs/settings-overlay.md: every row has its three
// help parts, keyed rows have values, keys and default keys are used once, nothing sits in Tweaks, and the whole menu
// draws with it. The game's own functions are stubbed here.
#include <cstdlib>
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

int main() {
  char tmpl[] = "/tmp/nfsu1_table_test_XXXXXX";
  if (!mkdtemp(tmpl)) return 2;
  setenv("HOME", tmpl, 1);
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
    CHECK(!r.tweak && r.section != OV_TWEAKS);              // nothing here changes the original game
    CHECK(r.choices && r.n > 0 && r.def >= 0 && r.def < r.n);
    for (int c = 0; c < r.n; c++) CHECK(filled(r.choices[c]));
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
  CHECK(!sections.count(OV_TWEAKS));

  int nc = 0;
  const OverlayControl *controls = overlay_game_controls(&nc);
  std::set<std::string> default_keys;
  std::set<int> used;
  for (int i = 0; i < nc; i++) {
    CHECK(controls[i].console_control >= 0 && controls[i].console_control < XB_COUNT);
    CHECK(filled(controls[i].function) && filled(controls[i].default_key));
    CHECK(default_keys.insert(controls[i].default_key).second);
    CHECK(used.insert(controls[i].console_control).second);
  }
  CHECK(std::string(overlay_game_info()->title) == "NFS Underground" && overlay_game_info()->pad == OV_PAD_XBOX);

  // rows do what they say
  const OverlayRow *fx = find("Effects");
  CHECK(fx != nullptr);
  row_choose(fx, 1);
  CHECK(std::string(getenv("NFSU2_AO")) == "1" && std::string(getenv("NFSU2_EFFECTS")) == "ssao" && g_reload == 1);
  row_choose(fx, 2);
  CHECK(std::string(getenv("NFSU2_AO")) == "0" && std::string(getenv("NFSU2_BLOOM")) == "0");
  row_choose(find("Gamma"), 1);
  CHECK(std::string(getenv("NFSU2_GAMMA")) == "modern" && g_reload == 3);
  row_choose(find("Show FPS"), 1);
  CHECK(nv2a_mtl_fps_overlay == 1);
  row_choose(find("Master Volume"), 3);
  CHECK(std::string(getenv("NFSU2_VOLUME")) == "30" && g_volume_set >= 1);
  row_choose(find("Resolution Scale"), 2);
  CHECK(g_opt[1] == 2);                                    // OPT_SCALE
  row_choose(find("Picture"), 1);
  CHECK(std::string(getenv("NFSU2_SCREEN")) == "crop");
  row_choose(find("Keyboard as Controller"), 1);
  CHECK(std::string(getenv("NFSU2_KEYBOARD")) == "2");

  // every section draws with every row focused
  RecordingDraw d;
  menu_open();
  CHECK((int)visible_sections().size() == 4);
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
