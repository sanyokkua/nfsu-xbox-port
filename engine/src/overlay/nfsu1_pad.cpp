// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The NFS Underground (Xbox) port authors
//
// nfsu1_pad.cpp: the game's pads. xinput_device.c (RECOMP_KIT_INPUT) asks here for the report of a port; the values come
// from the porting kit's input map (overlay/), which also holds the keyboard and the press latch.
//
// What the game gets is what it got before the kit: no dead zone and no stick range (the game has its own), triggers
// axis >> 7, Y -1 - axis, analog buttons 0 or 255 (the Xbox console's "exact" conversion in input_map.cpp; proof:
// engine/tests/nfsu1_pad_test.cpp).
//
// Back and Start on port 0 go through the chord guard (nfsu1_pad.h): the Back + Start chord that opens the settings menu
// never reaches the game, and Back or Start alone reaches it 120 ms late (or at once when let go sooner).
//
// Dev only: NFSU2_PAD_LOG=1 prints every change of what a port reports. NFSU1_PAUSE_TEST="<race step>:open|close|shot,..."
// (a proof tool for the menu's pause) presses F1, or takes an overlay shot (NFSU1_OVERLAY_SHOT), at those race steps.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "nfsu1_pad.h"
#include "core/overlay_core.h"
#include "overlay.h"

using namespace ov;

namespace {

void log_change(int port, const XBOX_GAMEPAD &g) {
  static int on = -1;
  static XBOX_GAMEPAD last[XBOX_MAX_CONTROLLERS];
  static bool had[XBOX_MAX_CONTROLLERS];
  if (on < 0) on = getenv("NFSU2_PAD_LOG") ? 1 : 0;
  if (!on || port < 0 || port >= XBOX_MAX_CONTROLLERS) return;
  if (had[port] && !std::memcmp(&last[port], &g, sizeof g)) return;
  had[port] = true;
  last[port] = g;
  static const auto t0 = std::chrono::steady_clock::now();
  long ms = (long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
  std::fprintf(stderr, "[pad] %ld port %d btn=%04X a=%d,%d,%d,%d,%d,%d,%d,%d L=%d,%d R=%d,%d\n", ms, port, g.wButtons,
               g.bAnalogButtons[0], g.bAnalogButtons[1], g.bAnalogButtons[2], g.bAnalogButtons[3], g.bAnalogButtons[4],
               g.bAnalogButtons[5], g.bAnalogButtons[6], g.bAnalogButtons[7], g.sThumbLX, g.sThumbLY, g.sThumbRX,
               g.sThumbRY);
}

Nfsu1ChordGuard g_guard;
double g_guard_ms = 120.0;

double now_ms() {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

extern "C" {

// Game thread, after each game step: NFSU1_PAUSE_TEST. The F1 press goes through the overlay's own key path.
void nfsu1_overlay_test_step(long race_step) {
  struct Step { long at; char what; };
  static std::vector<Step> steps;
  static int parsed;
  if (!parsed) {
    parsed = 1;
    const char *p = getenv("NFSU1_PAUSE_TEST");
    while (p && *p) {
      char *end;
      long at = strtol(p, &end, 10);
      if (*end != ':') break;
      steps.push_back({at, end[1]});
      p = strchr(end, ',');
      p = p ? p + 1 : nullptr;
    }
    if (!steps.empty()) std::fprintf(stderr, "[pause] test: %d steps by race step\n", (int)steps.size());
  }
  for (const Step &s : steps) {
    if (s.at != race_step) continue;
    std::fprintf(stderr, "[pause] test: %s at race step %ld\n", s.what == 's' ? "shot" : "F1", race_step);
    if (s.what == 's') {
      __atomic_add_fetch(&core().shot_pending, 1, __ATOMIC_RELAXED);   // dev only: the render thread takes it
    } else {
      post_key("F1", true, 0);
      post_key("F1", false, 0);
    }
  }
}

// Tests: 0 turns the chord guard off.
void nfsu1_pad_set_chord_window(double ms) { g_guard_ms = ms; }

// Main thread, after overlay_settings_load.
void nfsu1_pad_setup(void) {
  overlay_set_dead_zone(0);                  // no stick shaping: the values pass through (stick_range is off by default)
  const char *latch = getenv("RECOMP_PAD_LATCH"), *reads = getenv("RECOMP_PAD_MIN_READS");
  overlay_set_latch(!(latch && *latch == '0'), reads ? atoi(reads) : 2);
}

// Game thread. 0: no pad on that port.
int nfsu1_kit_pad_read(unsigned port, XBOX_GAMEPAD *pad) {
  ConsoleValue v[XB_COUNT];
  if (overlay_input_read_game((int)port, v) != XB_COUNT) return 0;
  if (port == 0) nfsu1_chord_guard(g_guard, v, now_ms(), g_guard_ms, overlay_input_map()->min_reads, overlay_input_blocked() != 0);
  nfsu1_gamepad(v, pad);
  log_change((int)port, *pad);
  return 1;
}

void nfsu1_kit_pad_rumble(unsigned port, unsigned low, unsigned high) { overlay_rumble((int)port, (uint16_t)low, (uint16_t)high); }

int nfsu1_kit_pad_present(unsigned port) { return (int)port < overlay_input_ports(); }

}  // extern "C"
