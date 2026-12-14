// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The porting kit authors
#include "input_map.h"

#include <cctype>

namespace ov {
namespace {

// PS1 and PS2. The PS2's face buttons, shoulders, D-pad and L2/R2 carry pressure.
const ConsoleControl kPs[PS_COUNT] = {
  {"Cross", POS_SOUTH, true},   {"Circle", POS_EAST, true},  {"Square", POS_WEST, true}, {"Triangle", POS_NORTH, true},
  {"L1", POS_L1, true},         {"R1", POS_R1, true},        {"L2", POS_LT, true},       {"R2", POS_RT, true},
  {"L3", POS_LSTICK, false},    {"R3", POS_RSTICK, false},   {"Select", POS_BACK, false}, {"Start", POS_START, false},
  {"Up", POS_DPAD_UP, true},    {"Down", POS_DPAD_DOWN, true}, {"Left", POS_DPAD_LEFT, true}, {"Right", POS_DPAD_RIGHT, true},
  {"Left stick X", POS_LX, false}, {"Left stick Y", POS_LY, false},
  {"Right stick X", POS_RX, false}, {"Right stick Y", POS_RY, false},
};

// Original Xbox: A B X Y Black White L R are analog. Black and White take the shoulders, L and R the triggers.
const ConsoleControl kXbox[XB_COUNT] = {
  {"A", POS_SOUTH, true},       {"B", POS_EAST, true},       {"X", POS_WEST, true},      {"Y", POS_NORTH, true},
  {"Black", POS_R1, true},      {"White", POS_L1, true},     {"L", POS_LT, true},        {"R", POS_RT, true},
  {"Back", POS_BACK, false},    {"Start", POS_START, false}, {"Left stick click", POS_LSTICK, false},
  {"Right stick click", POS_RSTICK, false},
  {"Up", POS_DPAD_UP, false},   {"Down", POS_DPAD_DOWN, false}, {"Left", POS_DPAD_LEFT, false}, {"Right", POS_DPAD_RIGHT, false},
  {"Left stick X", POS_LX, false}, {"Left stick Y", POS_LY, false},
  {"Right stick X", POS_RX, false}, {"Right stick Y", POS_RY, false},
};

// Xbox 360 (and an XInput game on PC).
const ConsoleControl kX360[X3_COUNT] = {
  {"A", POS_SOUTH, false},      {"B", POS_EAST, false},      {"X", POS_WEST, false},     {"Y", POS_NORTH, false},
  {"LB", POS_L1, false},        {"RB", POS_R1, false},       {"LT", POS_LT, false},      {"RT", POS_RT, false},
  {"Back", POS_BACK, false},    {"Start", POS_START, false}, {"Left stick click", POS_LSTICK, false},
  {"Right stick click", POS_RSTICK, false},
  {"Up", POS_DPAD_UP, false},   {"Down", POS_DPAD_DOWN, false}, {"Left", POS_DPAD_LEFT, false}, {"Right", POS_DPAD_RIGHT, false},
  {"Left stick X", POS_LX, false}, {"Left stick Y", POS_LY, false},
  {"Right stick X", POS_RX, false}, {"Right stick Y", POS_RY, false},
};

const ConsoleDef kDefs[] = {
  {"PlayStation", kPs, PS_COUNT, false, false},
  {"Xbox", kXbox, XB_COUNT, true, true},
  {"Xbox 360", kX360, X3_COUNT, true, false},
  {"PC (XInput)", kX360, X3_COUNT, true, false},
};

}  // namespace

const ConsoleDef &console_def(int console) { return kDefs[console >= 0 && console < 4 ? console : 0]; }

int control_for_pos(int console, int pos) {
  const ConsoleDef &d = console_def(console);
  for (int i = 0; i < d.count; i++)
    if (d.controls[i].pos == pos) return i;
  return -1;
}

bool control_is_axis(int console, int control) {
  const ConsoleDef &d = console_def(console);
  return control >= 0 && control < d.count && d.controls[control].pos >= POS_LX;
}

bool control_is_trigger(int console, int control) {
  const ConsoleDef &d = console_def(console);
  return control >= 0 && control < d.count && d.controls[control].pos >= POS_LT && d.controls[control].pos < POS_LX;
}

std::string control_key_name(int console, int control) {
  const ConsoleDef &d = console_def(console);
  std::string s;
  if (control < 0 || control >= d.count) return s;
  for (const char *p = d.controls[control].name; *p; p++) s += *p == ' ' ? '_' : (char)std::tolower((unsigned char)*p);
  return s;
}

}  // namespace ov
