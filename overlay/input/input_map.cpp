// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The porting kit authors
#include "input_map.h"

#include <algorithm>
#include <cmath>

namespace ov {
namespace {

const float kButtonDown = 0.5f;     // a pad button or a direction counts as pressed from here
const float kTriggerDown = 0.25f;   // a trigger counts as "down" from here (its value is always reported)

uint8_t byte_of(float x) { return (uint8_t)std::lround(std::min(1.0f, std::max(0.0f, x)) * 255.0f); }

// A stick pair through the dead zone: inside it nothing, outside it the rest of the travel is stretched to 0..1.
void stick(float x, float y, float dead, float *ox, float *oy) {
  float m = std::sqrt(x * x + y * y);
  if (m <= dead || m <= 0.0f) { *ox = *oy = 0; return; }
  float k = std::min(1.0f, (m - dead) / (1.0f - dead)) / m;
  *ox = x * k;
  *oy = y * k;
}

}  // namespace

void input_map_init(InputMap &m, int console) {
  m.console = console;
  m.key.assign(console_def(console).count, "");
  m.default_key = m.key;
  m.keys_down.clear();
}

void input_map_set_default(InputMap &m, int control, const char *key) {
  if (control < 0 || control >= (int)m.key.size()) return;
  m.default_key[control] = m.key[control] = key ? key : "";
}

void input_map_bind(InputMap &m, int control, const char *key) {
  if (control < 0 || control >= (int)m.key.size() || !key) return;
  for (size_t i = 0; i < m.key.size(); i++)
    if ((int)i != control && m.key[i] == key) m.key[i] = m.key[control];   // the other control takes the old key
  m.key[control] = key;
}

void input_map_reset_keys(InputMap &m) { m.key = m.default_key; }

void input_map_key_event(InputMap &m, const char *key, bool down) {
  auto it = std::find(m.keys_down.begin(), m.keys_down.end(), key);
  if (down && it == m.keys_down.end()) m.keys_down.push_back(key);
  if (!down && it != m.keys_down.end()) m.keys_down.erase(it);
}

bool input_map_key_is_down(const InputMap &m, const char *key) {
  return std::find(m.keys_down.begin(), m.keys_down.end(), key) != m.keys_down.end();
}

void input_map_read(const InputMap &m, const InputPad &pad, ConsoleValue *out) {
  const ConsoleDef &d = console_def(m.console);
  float sx[2], sy[2];
  stick(pad.v[POS_LX], pad.v[POS_LY], m.dead_zone, &sx[0], &sy[0]);
  stick(pad.v[POS_RX], pad.v[POS_RY], m.dead_zone, &sx[1], &sy[1]);
  for (int i = 0; i < d.count; i++) {
    int pos = d.controls[i].pos;
    ConsoleValue r;
    if (pos >= POS_LX) {                                       // a stick axis, in the console's direction
      float c = pos == POS_LX ? sx[0] : pos == POS_RX ? sx[1] : pos == POS_LY ? sy[0] : sy[1];
      if ((pos == POS_LY || pos == POS_RY) && d.y_up) c = -c;
      r.value = (uint8_t)std::lround(std::min(255.0f, std::max(0.0f, 127.5f + c * 127.5f)));
      r.axis = (int16_t)std::lround(c * 32767.0f);
      r.down = c != 0.0f;
    } else {
      bool key = !m.key[i].empty() && input_map_key_is_down(m, m.key[i].c_str());
      if (pos >= POS_LT) {                                     // a trigger: its level, or full when its key is down
        float t = pad.v[pos];
        r.value = key ? 255 : byte_of(t);
        r.down = key || t > kTriggerDown;
      } else {                                                 // a digital button; a pressure control reads full
        r.down = key || pad.v[pos] >= kButtonDown;
        r.value = r.down ? 255 : 0;
      }
    }
    out[i] = r;
  }
}

}  // namespace ov
