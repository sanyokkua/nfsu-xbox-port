// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The porting kit authors
//
// What the two SDL adapters share: running the main-thread requests, and choosing which of several pads is "the" pad.
#ifndef OVERLAY_SDL_COMMON_H
#define OVERLAY_SDL_COMMON_H

#include <cmath>
#include <cstring>

#include "../core/overlay_core.h"

namespace ov {

// Fullscreen, opening a folder and quitting must happen on the main thread; the menu only asks.
inline void run_requests() {
  Request r;
  while (pop_request(r)) {
    if (r.what == OVERLAY_REQ_FULLSCREEN_ON) overlay_host_fullscreen(1);
    else if (r.what == OVERLAY_REQ_FULLSCREEN_OFF) overlay_host_fullscreen(0);
    else if (r.what == OVERLAY_REQ_OPEN_FOLDER) overlay_host_open_folder(r.arg.c_str());
    else if (r.what == OVERLAY_REQ_QUIT) overlay_host_quit();
  }
}

// Up to four open pads. The pad that was touched last is the active one; that is the one the game and the menu read.
struct PadSet {
  enum { MAX = 4 };
  InputPad now[MAX], before[MAX];
  bool used[MAX] = {};
  int active = -1;

  int add() {
    for (int i = 0; i < MAX; i++)
      if (!used[i]) { used[i] = true; now[i] = before[i] = InputPad(); if (active < 0) active = i; return i; }
    return -1;
  }
  void remove(int i) {
    used[i] = false;
    now[i] = before[i] = InputPad();
    if (active == i) { active = -1; for (int k = 0; k < MAX; k++) if (used[k]) { active = k; break; } }
  }
  // Call after the adapter has filled now[i] for every used pad: returns the active pad (not connected when none).
  const InputPad &update() {
    static const InputPad none;
    for (int i = 0; i < MAX; i++) {
      if (!used[i]) continue;
      for (int p = 0; p < POS_COUNT; p++)
        if (std::fabs(now[i].v[p] - before[i].v[p]) > 0.25f) active = i;
      before[i] = now[i];
    }
    return active >= 0 ? now[active] : none;
  }
};

}  // namespace ov

#endif
