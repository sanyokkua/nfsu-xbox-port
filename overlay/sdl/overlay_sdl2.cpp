// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The porting kit authors
//
// The SDL2 adapter (sdl2-compat works too): SDL events and game controller state in, core input out.
// Build this or overlay_sdl3.cpp.
#include <SDL.h>

#include <algorithm>
#include <cstdio>

#include "../overlay.h"
#include "sdl_common.h"

using namespace ov;

namespace {

SDL_Window *g_window = nullptr;
PadSet g_pads;
SDL_GameController *g_controller[PadSet::MAX] = {};
SDL_JoystickID g_id[PadSet::MAX] = {};

int mods_of(Uint16 m) { return ((m & KMOD_SHIFT) ? MOD_SHIFT : 0) | ((m & KMOD_GUI) ? MOD_GUI : 0); }

void open_pad(int index) {
  SDL_GameController *gc = SDL_GameControllerOpen(index);
  if (!gc) return;
  SDL_JoystickID id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(gc));
  for (int i = 0; i < PadSet::MAX; i++)
    if (g_controller[i] && g_id[i] == id) return;           // already open: SDL returned the same one
  int slot = g_pads.add();
  if (slot < 0) { SDL_GameControllerClose(gc); return; }
  g_controller[slot] = gc;
  g_id[slot] = id;
}

void close_pad(SDL_JoystickID id) {
  for (int i = 0; i < PadSet::MAX; i++)
    if (g_controller[i] && g_id[i] == id) {
      SDL_GameControllerClose(g_controller[i]);
      g_controller[i] = nullptr;
      g_pads.remove(i);
    }
}

float axis(SDL_GameController *gc, SDL_GameControllerAxis a) { return std::max(-1.0f, SDL_GameControllerGetAxis(gc, a) / 32767.0f); }

// (SDL3 needs no hint: its gamepad buttons are SOUTH/EAST/WEST/NORTH, by position.)
// SDL2 has no button label call: the pad's type says which letters its face buttons carry.
int layout_of(SDL_GameController *gc) {
  switch (SDL_GameControllerGetType(gc)) {
    case SDL_CONTROLLER_TYPE_PS3: case SDL_CONTROLLER_TYPE_PS4: case SDL_CONTROLLER_TYPE_PS5: return LAYOUT_PLAYSTATION;
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO: case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT: case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
      return LAYOUT_NINTENDO;
    default: return LAYOUT_XBOX;
  }
}

void fill(SDL_GameController *gc, InputPad &p) {
  static const struct { int pos; SDL_GameControllerButton button; } buttons[] = {
    {POS_SOUTH, SDL_CONTROLLER_BUTTON_A}, {POS_EAST, SDL_CONTROLLER_BUTTON_B}, {POS_WEST, SDL_CONTROLLER_BUTTON_X},
    {POS_NORTH, SDL_CONTROLLER_BUTTON_Y}, {POS_L1, SDL_CONTROLLER_BUTTON_LEFTSHOULDER}, {POS_R1, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER},
    {POS_BACK, SDL_CONTROLLER_BUTTON_BACK}, {POS_START, SDL_CONTROLLER_BUTTON_START}, {POS_GUIDE, SDL_CONTROLLER_BUTTON_GUIDE},
    {POS_LSTICK, SDL_CONTROLLER_BUTTON_LEFTSTICK}, {POS_RSTICK, SDL_CONTROLLER_BUTTON_RIGHTSTICK},
    {POS_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_UP}, {POS_DPAD_DOWN, SDL_CONTROLLER_BUTTON_DPAD_DOWN},
    {POS_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_LEFT}, {POS_DPAD_RIGHT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT}};
  for (const auto &b : buttons) p.v[b.pos] = SDL_GameControllerGetButton(gc, b.button) ? 1.0f : 0.0f;
  p.v[POS_LX] = axis(gc, SDL_CONTROLLER_AXIS_LEFTX);
  p.v[POS_LY] = axis(gc, SDL_CONTROLLER_AXIS_LEFTY);
  p.v[POS_RX] = axis(gc, SDL_CONTROLLER_AXIS_RIGHTX);
  p.v[POS_RY] = axis(gc, SDL_CONTROLLER_AXIS_RIGHTY);
  p.v[POS_LT] = std::max(0.0f, axis(gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT));
  p.v[POS_RT] = std::max(0.0f, axis(gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT));
  p.connected = true;
  p.layout = layout_of(gc);
  const char *name = SDL_GameControllerName(gc);
  std::snprintf(p.name, sizeof p.name, "%s", name ? name : "controller");
}

}  // namespace

extern "C" {

void overlay_init(SDL_Window *window) {
  SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");   // by position: A is south on every pad (default is 1)
  g_window = window;
  for (int i = 0; i < SDL_NumJoysticks(); i++)
    if (SDL_IsGameController(i)) open_pad(i);
  core_init(core_now_ms());
}

int overlay_sdl_event(const SDL_Event *e) {
  switch (e->type) {
    case SDL_KEYDOWN: case SDL_KEYUP: {
      const char *name = SDL_GetKeyName(e->key.keysym.sym);
      bool down = e->type == SDL_KEYDOWN;
      int mods = mods_of(e->key.keysym.mod);
      bool used = key_would_be_used(name, down, mods);
      if (!e->key.repeat) post_key(name, down, mods);      // the core does its own repeat
      return used ? 1 : 0;                                  // key-ups always pass, so the game sees keys released
    }
    case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: {
      int w = 1, h = 1;
      if (g_window) SDL_GetWindowSize(g_window, &w, &h);
      if (e->button.button == SDL_BUTTON_LEFT)
        post_mouse_button((float)e->button.x / std::max(1, w), (float)e->button.y / std::max(1, h), e->type == SDL_MOUSEBUTTONDOWN);
      return core().open_mirror.load();
    }
    case SDL_MOUSEWHEEL:
      post_wheel((float)e->wheel.y);
      return core().open_mirror.load();
    case SDL_MOUSEMOTION:
      return core().open_mirror.load();
    case SDL_CONTROLLERDEVICEADDED: open_pad(e->cdevice.which); return 0;
    case SDL_CONTROLLERDEVICEREMOVED: close_pad(e->cdevice.which); return 0;
    case SDL_CONTROLLERBUTTONDOWN: return input_blocked() ? 1 : 0;   // releases always pass
    case SDL_WINDOWEVENT:
      if (e->window.event == SDL_WINDOWEVENT_FOCUS_LOST) post_release_all();
      return 0;
    default: return 0;
  }
}

void overlay_main_tick(void) {
  for (int i = 0; i < PadSet::MAX; i++)
    if (g_controller[i]) fill(g_controller[i], g_pads.now[i]);
  post_pad(g_pads.update());
  run_requests();
}

}  // extern "C"
