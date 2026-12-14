// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The NFS Underground (Xbox) port authors
//
// The report the game reads, built from the kit's input map output for the original Xbox (overlay/input/input_map.h).
// Header only, so the equivalence test can use it as the game does.
#ifndef NFSU1_PAD_H
#define NFSU1_PAD_H

#include <cstring>

#include "input/input_map.h"
#include "xinput_xbox.h"

// v: one ConsoleValue per Xbox control (ov::XB_COUNT of them). The enum order of A..R is the XBOX_BUTTON_* index.
inline void nfsu1_gamepad(const ov::ConsoleValue *v, XBOX_GAMEPAD *g) {
  std::memset(g, 0, sizeof *g);
  WORD b = 0;
  if (v[ov::XB_UP].down) b |= XBOX_GAMEPAD_DPAD_UP;
  if (v[ov::XB_DOWN].down) b |= XBOX_GAMEPAD_DPAD_DOWN;
  if (v[ov::XB_LEFT].down) b |= XBOX_GAMEPAD_DPAD_LEFT;
  if (v[ov::XB_RIGHT].down) b |= XBOX_GAMEPAD_DPAD_RIGHT;
  if (v[ov::XB_START].down) b |= XBOX_GAMEPAD_START;
  if (v[ov::XB_BACK].down) b |= XBOX_GAMEPAD_BACK;
  if (v[ov::XB_LCLICK].down) b |= XBOX_GAMEPAD_LEFT_THUMB;
  if (v[ov::XB_RCLICK].down) b |= XBOX_GAMEPAD_RIGHT_THUMB;
  g->wButtons = b;
  for (int k = 0; k < 8; k++) g->bAnalogButtons[k] = v[ov::XB_A + k].value;
  g->sThumbLX = v[ov::XB_LSTICK_X].axis;
  g->sThumbLY = v[ov::XB_LSTICK_Y].axis;
  g->sThumbRX = v[ov::XB_RSTICK_X].axis;
  g->sThumbRY = v[ov::XB_RSTICK_Y].axis;
}

#endif
