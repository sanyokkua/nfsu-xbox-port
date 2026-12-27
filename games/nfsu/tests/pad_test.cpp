// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The NFS Underground (Xbox) port authors
//
// The game must get bit-identical input to what xinput_device.c's SDL code gave it. This test holds a copy of that code's
// arithmetic (the "oracle", test only) and compares it with the kit path (SDL adapter conversion -> input map -> the
// port's report) for every int16 stick value, every trigger value, every button combination, the old virtual keyboard's
// keys, and a random sequence of reads with presses (the press latch and min-reads).
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <unistd.h>
#include <vector>

#include "../../../overlay/core/overlay_core.h"
#include "../../../overlay/sdl/sdl_common.h"
#include "../../../overlay/tests/test.h"

#include "common/xbox_pad.h"

using namespace ov;

// The game's own functions that the options table calls, stubbed.
extern "C" {
int nfsu1_option_get(int) { return 0; }
double xbox_video_aspect(void) { return 16.0 / 9.0; }
void nfsu1_option_set(int, int) {}
void nv2a_mtl_post_reload(void) {}
void xa2_set_master_volume(float) {}
void xa2_set_mute(int) {}
volatile int nv2a_mtl_fps_overlay, nv2a_mtl_fps_corner, nv2a_mtl_fps_size;
volatile int nv2a_vk_scale_pct, nv2a_vk_fxaa, nv2a_vk_aniso, nv2a_vk_square;
int game_stick_range(void) { return 0; }   // as in game.c
volatile float nfsu1_detail_distance = -1.0f;
volatile int sl_fps60_want = -1;
void game_picture_set(const char *) {}
int game_kit_pad_read(unsigned port, XBOX_GAMEPAD *pad);
void game_pad_setup(void);
void xbox_pad_set_chord_window(double ms);
}

// ---- what SDL gave the old code: the buttons by SDL's names, and the axes ----
enum { B_A, B_B, B_X, B_Y, B_BACK, B_START, B_LS, B_RS, B_LSH, B_RSH, B_UP, B_DOWN, B_LEFT, B_RIGHT, B_GUIDE, B_COUNT };
enum { A_LX, A_LY, A_RX, A_RY, A_LT, A_RT };
struct Sdl {
  bool b[B_COUNT] = {};
  int axis[6] = {};
};

// xinput_device.c before the kit (input_get_state), the value part, without the latch
static void oracle(const Sdl &s, XBOX_GAMEPAD *g) {
  std::memset(g, 0, sizeof *g);
  WORD btn = 0;
  if (s.b[B_UP]) btn |= XBOX_GAMEPAD_DPAD_UP;
  if (s.b[B_DOWN]) btn |= XBOX_GAMEPAD_DPAD_DOWN;
  if (s.b[B_LEFT]) btn |= XBOX_GAMEPAD_DPAD_LEFT;
  if (s.b[B_RIGHT]) btn |= XBOX_GAMEPAD_DPAD_RIGHT;
  if (s.b[B_START]) btn |= XBOX_GAMEPAD_START;
  if (s.b[B_BACK]) btn |= XBOX_GAMEPAD_BACK;
  if (s.b[B_LS]) btn |= XBOX_GAMEPAD_LEFT_THUMB;
  if (s.b[B_RS]) btn |= XBOX_GAMEPAD_RIGHT_THUMB;
  g->wButtons = btn;
  g->bAnalogButtons[XBOX_BUTTON_A] = s.b[B_A] ? 255 : 0;
  g->bAnalogButtons[XBOX_BUTTON_B] = s.b[B_B] ? 255 : 0;
  g->bAnalogButtons[XBOX_BUTTON_X] = s.b[B_X] ? 255 : 0;
  g->bAnalogButtons[XBOX_BUTTON_Y] = s.b[B_Y] ? 255 : 0;
  g->bAnalogButtons[XBOX_BUTTON_WHITE] = s.b[B_LSH] ? 255 : 0;
  g->bAnalogButtons[XBOX_BUTTON_BLACK] = s.b[B_RSH] ? 255 : 0;
  g->bAnalogButtons[XBOX_BUTTON_LTRIGGER] = (BYTE)(s.axis[A_LT] >> 7);
  g->bAnalogButtons[XBOX_BUTTON_RTRIGGER] = (BYTE)(s.axis[A_RT] >> 7);
  g->sThumbLX = (SHORT)s.axis[A_LX];
  g->sThumbLY = (SHORT)(-1 - s.axis[A_LY]);
  g->sThumbRX = (SHORT)s.axis[A_RX];
  g->sThumbRY = (SHORT)(-1 - s.axis[A_RY]);
}

// the SDL adapter's fill(): what a pad's state becomes before the map sees it
static InputPad adapter(const Sdl &s) {
  static const int pos[B_COUNT] = {POS_SOUTH, POS_EAST, POS_WEST, POS_NORTH, POS_BACK, POS_START, POS_LSTICK, POS_RSTICK,
                                   POS_L1, POS_R1, POS_DPAD_UP, POS_DPAD_DOWN, POS_DPAD_LEFT, POS_DPAD_RIGHT, POS_GUIDE};
  InputPad p;
  p.connected = true;
  for (int i = 0; i < B_COUNT; i++) p.v[pos[i]] = s.b[i] ? 1.0f : 0.0f;
  p.v[POS_LX] = axis_to_float((int16_t)s.axis[A_LX]);
  p.v[POS_LY] = axis_to_float((int16_t)s.axis[A_LY]);
  p.v[POS_RX] = axis_to_float((int16_t)s.axis[A_RX]);
  p.v[POS_RY] = axis_to_float((int16_t)s.axis[A_RY]);
  p.v[POS_LT] = trigger_to_float((int16_t)s.axis[A_LT]);
  p.v[POS_RT] = trigger_to_float((int16_t)s.axis[A_RT]);
  return p;
}

static bool same(const XBOX_GAMEPAD &a, const XBOX_GAMEPAD &b) { return std::memcmp(&a, &b, sizeof a) == 0; }

static unsigned g_seed = 20261214;
static unsigned rnd() { g_seed = g_seed * 1664525u + 1013904223u; return g_seed >> 8; }

static std::string g_dir;
static void fresh(int keys_mode) {
  core_reset();
  core_set_player_dir(g_dir);
  core_load();
  core_init(0);
  game_pad_setup();
  overlay_set_keys_mode(keys_mode);
  xbox_pad_set_chord_window(0);       // the equivalence tests compare with the old code, which had no chord guard
}

// a read as the game does it, through the bridge
static XBOX_GAMEPAD game_read() {
  XBOX_GAMEPAD g;
  std::memset(&g, 0x5A, sizeof g);
  CHECK(game_kit_pad_read(0, &g) == 1);
  return g;
}

// the map's own path, without the latch: for the exhaustive sweeps
static XBOX_GAMEPAD new_path(const Sdl &s) {
  post_pad(adapter(s));
  overlay_set_latch(0, 1);
  return game_read();
}

static void test_sticks_and_triggers_exhaustive() {
  fresh(KEYS_OFF);
  long checked = 0, wrong = 0;
  const int rest[3] = {0, 12345, -20000};
  for (int axis = 0; axis < 4; axis++)                   // every int16 on each stick axis, the others resting or not
    for (int r = 0; r < 3; r++)
      for (int v = -32768; v <= 32767; v++) {
        Sdl s;
        for (int k = 0; k < 4; k++) s.axis[k] = rest[(r + k) % 3];
        s.axis[axis] = v;
        XBOX_GAMEPAD want;
        oracle(s, &want);
        checked++;
        if (!same(new_path(s), want)) wrong++;
      }
  for (int axis = A_LT; axis <= A_RT; axis++)            // every trigger value (SDL: 0..32767), the other one resting or held
    for (int other : {0, 20000})
      for (int v = 0; v <= 32767; v++) {
        Sdl s;
        s.axis[axis] = v;
        s.axis[axis == A_LT ? A_RT : A_LT] = other;
        XBOX_GAMEPAD want;
        oracle(s, &want);
        checked++;
        if (!same(new_path(s), want)) wrong++;
      }
  for (unsigned mask = 0; mask < (1u << B_COUNT); mask++) {   // every combination of the 15 buttons
    for (int mid : {0, 1}) {
      Sdl s;
      for (int i = 0; i < B_COUNT; i++) s.b[i] = (mask >> i) & 1;
      if (mid) { s.axis[A_LX] = -777; s.axis[A_LY] = 31000; s.axis[A_RT] = 9000; }
      XBOX_GAMEPAD want;
      oracle(s, &want);
      checked++;
      if (!same(new_path(s), want)) wrong++;
    }
  }
  for (int n = 0; n < 200000; n++) {                     // and everything at once
    Sdl s;
    for (int i = 0; i < B_COUNT; i++) s.b[i] = rnd() & 1;
    for (int k = 0; k < 4; k++) s.axis[k] = (int)(rnd() & 0xFFFF) - 32768;
    s.axis[A_LT] = (int)(rnd() & 0x7FFF);
    s.axis[A_RT] = (int)(rnd() & 0x7FFF);
    XBOX_GAMEPAD want;
    oracle(s, &want);
    checked++;
    if (!same(new_path(s), want)) wrong++;
  }
  std::printf("equivalence: %ld pad states compared, %ld differ\n", checked, wrong);
  CHECK(wrong == 0);
  CHECK(checked > 400000);
  Sdl rest0;                                              // Y is -1 at rest
  XBOX_GAMEPAD g = new_path(rest0);
  CHECK(g.sThumbLY == -1 && g.sThumbRY == -1 && g.sThumbLX == 0 && g.wButtons == 0);
}

// ---- the old virtual keyboard: every key and random combinations ----
struct OldKey { const char *name; bool axis; int target; int dir; };   // button: target is B_*, axis: A_* and dir +-1
static const OldKey kOld[] = {
  {"Up", false, B_UP, 0}, {"Down", false, B_DOWN, 0}, {"Left", false, B_LEFT, 0}, {"Right", false, B_RIGHT, 0},
  {"Up", true, A_LY, -1}, {"Down", true, A_LY, 1}, {"Left", true, A_LX, -1}, {"Right", true, A_LX, 1},
  {"A", true, A_LX, -1}, {"D", true, A_LX, 1}, {"W", true, A_RT, 1}, {"S", true, A_LT, 1},
  {"Return", false, B_A, 0}, {"Keypad Enter", false, B_A, 0},   // Enter was Start too until 0.2.4
  {"Escape", false, B_B, 0}, {"Backspace", false, B_B, 0}, {"Space", false, B_X, 0}, {"Left Shift", false, B_Y, 0},
  {"Q", false, B_LSH, 0}, {"E", false, B_RSH, 0}, {"Tab", false, B_BACK, 0}, {"P", false, B_START, 0},
  {"I", true, A_RY, -1}, {"K", true, A_RY, 1}, {"J", true, A_RX, -1}, {"L", true, A_RX, 1},
};

// apple_keyboard.c's update(): a virtual pad, then the SDL values the old code read from it
static Sdl old_keyboard(const std::set<std::string> &held) {
  Sdl s;
  int sum[6] = {};
  for (const OldKey &k : kOld) {
    if (!held.count(k.name)) continue;
    if (!k.axis) s.b[k.target] = true;
    else sum[k.target] += k.dir;
  }
  for (int a = 0; a < 6; a++) {
    int v = sum[a] > 0 ? 1 : sum[a] < 0 ? -1 : 0;
    if (a >= A_LT) s.axis[a] = v > 0 ? 32767 : 0;              // at rest the trigger reads 0
    else s.axis[a] = v > 0 ? 32767 : v < 0 ? -32767 : 0;
  }
  return s;
}

static void test_old_keyboard() {
  fresh(KEYS_NO_PAD);
  overlay_set_latch(0, 1);
  std::set<std::string> names;
  for (const OldKey &k : kOld) names.insert(k.name);
  std::vector<std::string> all(names.begin(), names.end());
  long checked = 0, wrong = 0;
  auto run = [&](const std::set<std::string> &held) {
    for (const std::string &n : all) post_key(n.c_str(), held.count(n) > 0, 0);
    XBOX_GAMEPAD want, got = game_read();
    oracle(old_keyboard(held), &want);
    checked++;
    if (!same(got, want)) wrong++;
  };
  run({});
  for (const std::string &n : all) { run({n}); run({}); }
  for (int n = 0; n < 100000; n++) {
    std::set<std::string> held;
    for (const std::string &k : all)
      if (rnd() % 100 < 25) held.insert(k);
    run(held);
  }
  std::printf("equivalence: %ld keyboard states compared, %ld differ\n", checked, wrong);
  CHECK(wrong == 0 && checked > 100000);
  CHECK(overlay_input_ports() == 1 && port_source(0) == SRC_KEYS);
  post_pad(adapter(Sdl()));                              // a pad: the keyboard is off (mode 1)
  CHECK(overlay_input_ports() == 1 && port_source(0) == 0);
  overlay_set_keys_mode(KEYS_ALWAYS);                    // mode 2: its own port, the pad stays port 0
  CHECK(overlay_input_ports() == 2 && port_source(1) == SRC_KEYS);
  for (const std::string &n : all) post_key(n.c_str(), false, 0);
  post_key("Return", true, 0);
  XBOX_GAMEPAD g0, g1;
  CHECK(game_kit_pad_read(0, &g0) == 1 && game_kit_pad_read(1, &g1) == 1);
  CHECK(g0.wButtons == 0 && g0.bAnalogButtons[XBOX_BUTTON_A] == 0);
  CHECK(g1.wButtons == 0 && g1.bAnalogButtons[XBOX_BUTTON_A] == 255);
  CHECK(game_kit_pad_read(2, &g0) == 0);
  post_key("Return", false, 0);
  overlay_set_keys_mode(KEYS_OFF);
  post_pads(nullptr, nullptr, 0);
  CHECK(game_kit_pad_read(0, &g0) == 0);
}

// ---- the press latch and min-reads against the old code ----
struct OldLatch {
  uint32_t latch = 0, hold[4] = {};
  int min_reads;
  explicit OldLatch(int m) : min_reads(m) {}
  // the old input_get_state's latch part, on a report
  void read(XBOX_GAMEPAD *g) {
    uint32_t l = latch;
    latch = 0;
    uint32_t now = l;
    for (int k = 0; k < min_reads - 1; k++) l |= hold[k];
    for (int k = min_reads - 2; k > 0; k--) hold[k] = hold[k - 1];
    if (min_reads > 1) hold[0] = now;
    static const struct { int sdl; WORD dig; int ana; } m[] = {
      {B_A, 0, XBOX_BUTTON_A}, {B_B, 0, XBOX_BUTTON_B}, {B_X, 0, XBOX_BUTTON_X}, {B_Y, 0, XBOX_BUTTON_Y},
      {B_LSH, 0, XBOX_BUTTON_WHITE}, {B_RSH, 0, XBOX_BUTTON_BLACK},
      {B_UP, XBOX_GAMEPAD_DPAD_UP, -1}, {B_DOWN, XBOX_GAMEPAD_DPAD_DOWN, -1}, {B_LEFT, XBOX_GAMEPAD_DPAD_LEFT, -1},
      {B_RIGHT, XBOX_GAMEPAD_DPAD_RIGHT, -1}, {B_START, XBOX_GAMEPAD_START, -1}, {B_BACK, XBOX_GAMEPAD_BACK, -1},
      {B_LS, XBOX_GAMEPAD_LEFT_THUMB, -1}, {B_RS, XBOX_GAMEPAD_RIGHT_THUMB, -1}};
    for (unsigned k = 0; l && k < sizeof m / sizeof m[0]; k++)
      if (l & (1u << m[k].sdl)) {
        if (m[k].ana >= 0) g->bAnalogButtons[m[k].ana] = 255;
        else g->wButtons |= m[k].dig;
      }
    if ((l & (1u << 30)) && g->bAnalogButtons[XBOX_BUTTON_LTRIGGER] < 128) g->bAnalogButtons[XBOX_BUTTON_LTRIGGER] = 255;
    if ((l & (1u << 31)) && g->bAnalogButtons[XBOX_BUTTON_RTRIGGER] < 128) g->bAnalogButtons[XBOX_BUTTON_RTRIGGER] = 255;
  }
};

static void test_latch_equivalence() {
  static const int pos[B_COUNT] = {POS_SOUTH, POS_EAST, POS_WEST, POS_NORTH, POS_BACK, POS_START, POS_LSTICK, POS_RSTICK,
                                   POS_L1, POS_R1, POS_DPAD_UP, POS_DPAD_DOWN, POS_DPAD_LEFT, POS_DPAD_RIGHT, POS_GUIDE};
  for (int min_reads : {1, 2, 3, 5}) {
    fresh(KEYS_OFF);
    overlay_set_latch(1, min_reads);
    OldLatch old(min_reads);
    long reads = 0, wrong = 0;
    Sdl s;
    for (int n = 0; n < 200000; n++) {
      if (rnd() % 4 == 0) {                              // the pad moves between reads
        for (int i = 0; i < B_COUNT; i++) if (rnd() % 8 == 0) s.b[i] = !s.b[i];
        if (rnd() % 3 == 0) s.axis[A_LT] = rnd() % 3 ? (int)(rnd() % 32768) : 0;
        if (rnd() % 3 == 0) s.axis[A_RT] = rnd() % 3 ? (int)(rnd() % 32768) : 0;
        if (rnd() % 3 == 0) s.axis[A_LX] = (int)(rnd() & 0xFFFF) - 32768;
      }
      int events = rnd() % 3 == 0 ? 1 + rnd() % 3 : 0;  // SDL events since the last read
      post_pad(adapter(s));
      for (int e = 0; e < events; e++) {
        if (rnd() % 4) {                                 // a button down: a tap may be over already (the state above has it up)
          int b = rnd() % B_COUNT;
          if (b == B_GUIDE) continue;
          old.latch |= 1u << b;
          post_pad_press(0, pos[b]);
        } else {                                         // a trigger motion past a third
          int v = 10923 + rnd() % 21844, right = rnd() & 1;
          old.latch |= 1u << (right ? 31 : 30);
          post_pad_press(0, right ? POS_RT : POS_LT);
          (void)v;
        }
      }
      XBOX_GAMEPAD want, got = game_read();
      oracle(s, &want);
      old.read(&want);
      reads++;
      if (!same(got, want)) wrong++;
    }
    std::printf("equivalence: latch, min_reads %d: %ld reads compared, %ld differ\n", min_reads, reads, wrong);
    CHECK(wrong == 0);
  }
}

// The Back + Start chord guard (common/xbox_pad.h), on a fake clock: reads every 33 ms, a window of 120 ms, taps of 2 reads.
struct GuardRun {
  XboxChordGuard g;
  double t = 0;
  // one read with Back and Start as given; returns the bits the game sees (1 Back, 2 Start)
  int read(bool back, bool start, bool blocked = false) {
    ConsoleValue v[XB_COUNT] = {};
    v[XB_BACK].down = back; v[XB_START].down = start;
    v[XB_A].down = 1;                                     // anything else passes through
    xbox_chord_guard(g, v, t, 120.0, 2, blocked);
    CHECK(v[XB_A].down == 1);
    t += 33.0;
    return (v[XB_BACK].down ? 1 : 0) | (v[XB_START].down ? 2 : 0);
  }
};

static void test_chord_guard() {
  {  // Start held alone: up for the window, then down while held
    GuardRun r;
    int seen[8];
    for (int i = 0; i < 8; i++) seen[i] = r.read(false, true);
    CHECK(seen[0] == 0 && seen[1] == 0 && seen[2] == 0 && seen[3] == 0);   // 0, 33, 66, 99 ms
    CHECK(seen[4] == 2 && seen[7] == 2);                                    // 132 ms on
    CHECK(r.read(false, false) == 0);                                       // let go: nothing more
  }
  {  // a Start tap of 60 ms reaches the game once, for 2 reads, after it was let go
    GuardRun r;
    CHECK(r.read(false, true) == 0);
    CHECK(r.read(false, true) == 0);
    CHECK(r.read(false, false) == 2);
    CHECK(r.read(false, false) == 2);
    CHECK(r.read(false, false) == 0);
  }
  {  // Back, then Start 33 ms later: the chord; the game never sees either, also when let go one by one
    GuardRun r;
    CHECK(r.read(true, false) == 0);
    for (int i = 0; i < 10; i++) CHECK(r.read(true, true) == 0);
    CHECK(r.read(true, false) == 0);
    CHECK(r.read(false, false) == 0);
    CHECK(r.read(false, false) == 0);
  }
  {  // both in the same read, Start let go first, Back held on: Back stays swallowed until let go
    GuardRun r;
    CHECK(r.read(true, true) == 0);
    for (int i = 0; i < 10; i++) CHECK(r.read(true, false) == 0);
    CHECK(r.read(false, false) == 0);
    for (int i = 0; i < 4; i++) r.read(true, false);
    CHECK(r.read(true, false) == 1);                    // a new Back press afterwards works again
  }
  {  // the menu takes the input while Start is pending: nothing arrives later
    GuardRun r;
    CHECK(r.read(false, true) == 0);
    CHECK(r.read(false, false, true) == 0);
    CHECK(r.read(false, false) == 0);
    CHECK(r.read(false, false) == 0);
  }
  {  // a button still held when the menu gives the input back does not reach the game
    GuardRun r;
    CHECK(r.read(false, true, true) == 0);
    for (int i = 0; i < 10; i++) CHECK(r.read(false, true) == 0);
    CHECK(r.read(false, false) == 0);
  }
  {  // window 0: off, values pass through
    XboxChordGuard g;
    ConsoleValue v[XB_COUNT] = {};
    v[XB_BACK].down = v[XB_START].down = 1;
    xbox_chord_guard(g, v, 0, 0, 2, false);
    CHECK(v[XB_BACK].down && v[XB_START].down);
  }
}

int main() {
  char tmpl[] = "/tmp/nfsu1_pad_test_XXXXXX";
  if (!mkdtemp(tmpl)) return 2;
  g_dir = std::string(tmpl) + "/NFS Underground";
  setenv("HOME", tmpl, 1);
  unsetenv("RECOMP_PAD_LATCH");
  unsetenv("RECOMP_PAD_MIN_READS");
  test_sticks_and_triggers_exhaustive();
  test_old_keyboard();
  test_latch_equivalence();
  test_chord_guard();
  std::string c = std::string("rm -rf '") + tmpl + "'";
  if (system(c.c_str())) {}
  return TEST_RESULT();
}
