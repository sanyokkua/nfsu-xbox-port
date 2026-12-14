// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The porting kit authors
#include "../input/input_map.h"
#include "test.h"

using namespace ov;

static InputPad pad() { return InputPad(); }

static void read(int console, const InputPad &p, std::vector<ConsoleValue> &out, InputMap *mp = nullptr) {
  InputMap m;
  input_map_init(m, console);
  if (mp) m = *mp;
  out.assign(m.key.size(), ConsoleValue());
  input_map_read(m, p, out.data());
}

// every console: pressing the pad position gives the console control the default map names
static void test_default_positions() {
  struct Case { int console; int pos; int control; };
  const Case cases[] = {
    {CONSOLE_PS, POS_SOUTH, PS_CROSS}, {CONSOLE_PS, POS_EAST, PS_CIRCLE}, {CONSOLE_PS, POS_WEST, PS_SQUARE},
    {CONSOLE_PS, POS_NORTH, PS_TRIANGLE}, {CONSOLE_PS, POS_L1, PS_L1}, {CONSOLE_PS, POS_R1, PS_R1},
    {CONSOLE_PS, POS_LT, PS_L2}, {CONSOLE_PS, POS_RT, PS_R2}, {CONSOLE_PS, POS_LSTICK, PS_L3},
    {CONSOLE_PS, POS_RSTICK, PS_R3}, {CONSOLE_PS, POS_BACK, PS_SELECT}, {CONSOLE_PS, POS_START, PS_START},
    {CONSOLE_PS, POS_DPAD_UP, PS_UP}, {CONSOLE_PS, POS_DPAD_DOWN, PS_DOWN}, {CONSOLE_PS, POS_DPAD_LEFT, PS_LEFT},
    {CONSOLE_PS, POS_DPAD_RIGHT, PS_RIGHT},
    {CONSOLE_XBOX, POS_SOUTH, XB_A}, {CONSOLE_XBOX, POS_EAST, XB_B}, {CONSOLE_XBOX, POS_WEST, XB_X},
    {CONSOLE_XBOX, POS_NORTH, XB_Y}, {CONSOLE_XBOX, POS_L1, XB_WHITE}, {CONSOLE_XBOX, POS_R1, XB_BLACK},
    {CONSOLE_XBOX, POS_LT, XB_L}, {CONSOLE_XBOX, POS_RT, XB_R}, {CONSOLE_XBOX, POS_BACK, XB_BACK},
    {CONSOLE_XBOX, POS_START, XB_START}, {CONSOLE_XBOX, POS_LSTICK, XB_LCLICK}, {CONSOLE_XBOX, POS_RSTICK, XB_RCLICK},
    {CONSOLE_XBOX, POS_DPAD_UP, XB_UP}, {CONSOLE_XBOX, POS_DPAD_DOWN, XB_DOWN}, {CONSOLE_XBOX, POS_DPAD_LEFT, XB_LEFT},
    {CONSOLE_XBOX, POS_DPAD_RIGHT, XB_RIGHT},
    {CONSOLE_X360, POS_SOUTH, X3_A}, {CONSOLE_X360, POS_EAST, X3_B}, {CONSOLE_X360, POS_WEST, X3_X},
    {CONSOLE_X360, POS_NORTH, X3_Y}, {CONSOLE_X360, POS_L1, X3_LB}, {CONSOLE_X360, POS_R1, X3_RB},
    {CONSOLE_X360, POS_LT, X3_LT}, {CONSOLE_X360, POS_RT, X3_RT}, {CONSOLE_X360, POS_BACK, X3_BACK},
    {CONSOLE_X360, POS_START, X3_START}, {CONSOLE_X360, POS_LSTICK, X3_LCLICK}, {CONSOLE_X360, POS_RSTICK, X3_RCLICK},
    {CONSOLE_X360, POS_DPAD_UP, X3_UP}, {CONSOLE_X360, POS_DPAD_DOWN, X3_DOWN}, {CONSOLE_X360, POS_DPAD_LEFT, X3_LEFT},
    {CONSOLE_X360, POS_DPAD_RIGHT, X3_RIGHT},
    {CONSOLE_PC, POS_SOUTH, X3_A}, {CONSOLE_PC, POS_LT, X3_LT}, {CONSOLE_PC, POS_L1, X3_LB},
  };
  for (const Case &c : cases) {
    CHECK(control_for_pos(c.console, c.pos) == c.control);
    InputPad p = pad();
    p.v[c.pos] = 1.0f;
    std::vector<ConsoleValue> out;
    read(c.console, p, out);
    CHECK(out[c.control].down == 1);
    CHECK(out[c.control].value == 255);
    int others = 0;                               // and nothing else lights up
    for (size_t i = 0; i < out.size(); i++)
      if ((int)i != c.control && out[i].down) others++;
    CHECK(others == 0);
  }
  // an idle pad: nothing down, sticks centred
  std::vector<ConsoleValue> out;
  read(CONSOLE_PS, pad(), out);
  for (int i = 0; i < PS_COUNT; i++) CHECK(!out[i].down);
  CHECK(out[PS_LSTICK_X].value == 128 && out[PS_LSTICK_X].axis == 0);
}

static void test_triggers() {
  const float levels[] = {0.0f, 0.5f, 1.0f};
  const int want[] = {0, 128, 255};
  for (int i = 0; i < 3; i++) {
    InputPad p = pad();
    p.v[POS_LT] = p.v[POS_RT] = levels[i];
    std::vector<ConsoleValue> out;
    read(CONSOLE_X360, p, out);
    CHECK(out[X3_LT].value == want[i] && out[X3_RT].value == want[i]);
    read(CONSOLE_PS, p, out);
    CHECK(out[PS_L2].value == want[i]);
    read(CONSOLE_XBOX, p, out);
    CHECK(out[XB_L].value == want[i]);
  }
  InputPad p = pad();
  p.v[POS_LT] = 0.1f;                            // a light pull is not "down", but its level is reported
  std::vector<ConsoleValue> out;
  read(CONSOLE_X360, p, out);
  CHECK(out[X3_LT].down == 0 && out[X3_LT].value == 26);
}

static void test_pressure() {
  CHECK(console_def(CONSOLE_PS).controls[PS_CROSS].pressure);
  CHECK(console_def(CONSOLE_XBOX).controls[XB_BLACK].pressure);
  CHECK(!console_def(CONSOLE_X360).controls[X3_A].pressure);
  InputPad p = pad();
  p.v[POS_EAST] = 1;                             // a digital button on a pressure control reads full pressure
  std::vector<ConsoleValue> out;
  read(CONSOLE_PS, p, out);
  CHECK(out[PS_CIRCLE].down == 1 && out[PS_CIRCLE].value == 255);
  read(CONSOLE_XBOX, p, out);
  CHECK(out[XB_B].value == 255);
}

static void test_dead_zone_and_y() {
  InputMap m;
  input_map_init(m, CONSOLE_PS);
  m.dead_zone = 0.2f;
  std::vector<ConsoleValue> out(m.key.size());
  InputPad p = pad();
  p.v[POS_LX] = 0.15f;                           // inside: nothing
  input_map_read(m, p, out.data());
  CHECK(out[PS_LSTICK_X].value == 128 && out[PS_LSTICK_X].axis == 0 && !out[PS_LSTICK_X].down);
  p.v[POS_LX] = 0.25f;                           // just outside: starts from zero, not from 0.25
  input_map_read(m, p, out.data());
  CHECK(out[PS_LSTICK_X].down && out[PS_LSTICK_X].axis > 0 && out[PS_LSTICK_X].axis < 3000);
  p.v[POS_LX] = 1.0f;
  input_map_read(m, p, out.data());
  CHECK(out[PS_LSTICK_X].value == 255 && out[PS_LSTICK_X].axis == 32767);
  p.v[POS_LX] = -1.0f;
  input_map_read(m, p, out.data());
  CHECK(out[PS_LSTICK_X].value == 0 && out[PS_LSTICK_X].axis == -32767);

  // Y: SDL says down is positive. PlayStation keeps that; Xbox and Xbox 360 report up as positive.
  p = pad();
  p.v[POS_LY] = -1.0f;                           // stick pushed up
  read(CONSOLE_PS, p, out);
  CHECK(out[PS_LSTICK_Y].value == 0 && out[PS_LSTICK_Y].axis == -32767);
  read(CONSOLE_X360, p, out);
  CHECK(out[X3_LSTICK_Y].value == 255 && out[X3_LSTICK_Y].axis == 32767);
  read(CONSOLE_XBOX, p, out);
  CHECK(out[XB_LSTICK_Y].value == 255);
  p.v[POS_LY] = 1.0f;                            // pushed down
  read(CONSOLE_X360, p, out);
  CHECK(out[X3_LSTICK_Y].value == 0);
  read(CONSOLE_PS, p, out);
  CHECK(out[PS_LSTICK_Y].value == 255);
  p = pad();                                     // the right stick follows the same rules
  p.v[POS_RY] = -1.0f;
  read(CONSOLE_X360, p, out);
  CHECK(out[X3_RSTICK_Y].value == 255);
  // a diagonal is cut by its length, not per axis: 0.15 and 0.15 is 0.21 long, past a 0.2 zone
  InputMap m2;
  input_map_init(m2, CONSOLE_PS);
  m2.dead_zone = 0.2f;
  p = pad();
  p.v[POS_LX] = p.v[POS_LY] = 0.15f;
  input_map_read(m2, p, out.data());
  CHECK(out[PS_LSTICK_X].down);
}

static void test_keys() {
  InputMap m;
  input_map_init(m, CONSOLE_PS);
  input_map_set_default(m, PS_CROSS, "W");
  input_map_set_default(m, PS_SQUARE, "S");
  std::vector<ConsoleValue> out(m.key.size());
  input_map_key_event(m, "W", true);
  input_map_read(m, pad(), out.data());
  CHECK(out[PS_CROSS].down && out[PS_CROSS].value == 255 && !out[PS_SQUARE].down);
  input_map_key_event(m, "W", false);
  input_map_read(m, pad(), out.data());
  CHECK(!out[PS_CROSS].down);

  input_map_bind(m, PS_CROSS, "S");              // S was Square's: the two swap
  CHECK(m.key[PS_CROSS] == "S" && m.key[PS_SQUARE] == "W");
  input_map_bind(m, PS_CIRCLE, "Space");         // a free key just binds
  CHECK(m.key[PS_CIRCLE] == "Space" && m.key[PS_CROSS] == "S");
  input_map_bind(m, PS_CROSS, "S");              // binding the same key again changes nothing
  CHECK(m.key[PS_CROSS] == "S" && m.key[PS_SQUARE] == "W");
  input_map_reset_keys(m);
  CHECK(m.key[PS_CROSS] == "W" && m.key[PS_SQUARE] == "S" && m.key[PS_CIRCLE].empty());

  input_map_key_event(m, "W", true);             // a key and a pad button both work, and a key on a trigger is full
  input_map_set_default(m, PS_L2, "Q");
  input_map_key_event(m, "Q", true);
  input_map_read(m, pad(), out.data());
  CHECK(out[PS_CROSS].down && out[PS_L2].value == 255 && out[PS_L2].down);
  CHECK(control_key_name(CONSOLE_PS, PS_LSTICK_X) == "left_stick_x" && control_key_name(CONSOLE_PS, PS_CROSS) == "cross");
}

int main() {
  test_default_positions();
  test_triggers();
  test_pressure();
  test_dead_zone_and_y();
  test_keys();
  return TEST_RESULT();
}
