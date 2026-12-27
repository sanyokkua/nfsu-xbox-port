// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The NFS Underground (Xbox) port authors
//
// Keys are the physical keys: a key event whose scancode is W drives the control bound to "W", whatever letter the layout
// puts on it (AZERTY: the key where QWERTY has W types Z).
#include <SDL.h>

#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>

#include "../../../overlay/core/overlay_core.h"
#include "../../../overlay/sdl/sdl_common.h"
#include "../../../overlay/tests/test.h"

using namespace ov;

extern "C" {
int nfsu1_option_get(int) { return 0; }
double xbox_video_aspect(void) { return 16.0 / 9.0; }
void nfsu1_option_set(int, int) {}
void nv2a_mtl_post_reload(void) {}
void xa2_set_master_volume(float) {}
void xa2_set_mute(int) {}
volatile int nv2a_mtl_fps_overlay, nv2a_mtl_fps_corner, nv2a_mtl_fps_size;
volatile int nv2a_vk_scale_pct, nv2a_vk_fxaa, nv2a_vk_aniso, nv2a_vk_square;
void xbox_pad_set_vibration(int) {}
volatile float nfsu1_detail_distance = -1.0f;
volatile int sl_fps60_want = -1;
void game_picture_set(const char *) {}
void overlay_host_quit(void) {}
void overlay_host_fullscreen(int) {}
}

static SDL_Event key(SDL_Scancode sc, SDL_Keycode sym, bool down) {
  SDL_Event e;
  std::memset(&e, 0, sizeof e);
  e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
  e.key.keysym.scancode = sc;
  e.key.keysym.sym = sym;
  return e;
}

int main() {
  char tmpl[] = "/tmp/nfsu1_key_test_XXXXXX";
  if (!mkdtemp(tmpl)) return 2;
  setenv("HOME", tmpl, 1);
  core_load();
  core_init(0);
  overlay_set_dead_zone(0);
  ConsoleValue v[XB_COUNT];

  CHECK(std::string(SDL_GetScancodeName(SDL_SCANCODE_W)) == "W" && std::string(SDL_GetScancodeName(SDL_SCANCODE_RETURN)) == "Return");
  SDL_Event e = key(SDL_SCANCODE_W, SDLK_z, true);      // AZERTY: the physical W key types Z
  overlay_sdl_event(&e);
  CHECK(overlay_input_read_game(0, v) == XB_COUNT && v[XB_R].down && v[XB_R].value == 255);   // W = throttle
  e = key(SDL_SCANCODE_W, SDLK_z, false);
  overlay_sdl_event(&e);
  overlay_input_read_game(0, v); overlay_input_read_game(0, v);     // past the latch
  CHECK(overlay_input_read_game(0, v) == XB_COUNT && !v[XB_R].down);

  e = key(SDL_SCANCODE_Z, SDLK_y, true);                // a key that types W (or Y) elsewhere is not W: no throttle, Z is unbound
  overlay_sdl_event(&e);
  CHECK(overlay_input_read_game(0, v) == XB_COUNT && !v[XB_R].down);
  e = key(SDL_SCANCODE_Z, SDLK_y, false);
  overlay_sdl_event(&e);
  e = key(SDL_SCANCODE_A, SDLK_q, true);                // the physical A key (steer left) on AZERTY
  overlay_sdl_event(&e);
  CHECK(overlay_input_read_game(0, v) == XB_COUNT && v[XB_LSTICK_X].axis == -32767);
  e = key(SDL_SCANCODE_A, SDLK_q, false);
  overlay_sdl_event(&e);
  e = key(SDL_SCANCODE_RETURN, SDLK_RETURN, true);      // Return is A, and not Start
  overlay_sdl_event(&e);
  CHECK(overlay_input_read_game(0, v) == XB_COUNT && v[XB_A].down && !v[XB_START].down);
  std::string c = std::string("rm -rf '") + tmpl + "'";
  if (system(c.c_str())) {}
  return TEST_RESULT();
}
