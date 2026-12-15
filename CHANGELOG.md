# Changelog

## Unreleased

- Settings: Master Volume now starts at 100 %, the game's own level (it was 50 %); a value you saved stays. Display mode:
  going back to a window from full screen gives the window its normal size again (it stayed nearly as big as the
  screen). Help texts corrected for Square Pixels (the scene does not change, only the sharpness), Gamma (Warm is also
  darker) and Show FPS. Every row is proven or marked in `docs/settings-audit.md`.
- Smooth picture: every frame now stays on screen for the same time, 4 refreshes of a 120 Hz display at 30 fps and 2
  at 60 fps. Before, 1 frame in 5 at 30 fps was shown a refresh early or late (a light judder). Frames appear about
  9 ms later than before.
- Settings menu: opening it while driving in a race pauses the game. The menu sends the game one Start press, so the game
  shows its own pause menu and the race timer stops; that pause menu stays when the settings menu closes (Start drives on).
  No press is sent when the race clock is not running (before the green light, the game's own pause, the results) or
  outside a race, so it can never un-pause the game or skip a screen.
- Controls: the Back + Start chord that opens the settings menu no longer reaches the game (before, the first of the two
  buttons could reach it). Back or Start alone now reaches the game 0.12 s late, or at
  once when let go sooner.
- Game speed: races now run exactly like the Xbox, at any Mac speed. Every game step gets the Xbox's frame time (two
  NTSC vblanks, 1001/30000 s) and the picture changes every two display refreshes, so the step sequence, the game's
  speed against the clock and the race timer match a console that never misses a frame. Before, each step took the
  Mac's measured frame time, so the physics changed with the frame rate and with every hitch. A late frame is caught up
  with whole steps; a stall of more than four steps pauses the game instead of speeding up afterwards. With a fixed
  seed, two races are bit-identical in every car, also with the Mac stalling (`docs/PORTING.md`, "Game clock").
- Game speed: the game's clock reads during a race follow the steps too, so wall time cannot change a race through
  effect seeds or timers.
- Settings: the Frame Rate row is gone (races always run at the Xbox's 30 fps). New Tweak **60 fps** (off): races at 60 fps
  with a constant shorter step (61/3600 s); this changes the game (cars handle about 1-3 % differently), experimental.
  An old `fps=60` / `NFSU2_FPS_CAP=60` line in `settings.ini` is dropped on update: the old 60 was not the original game.

- Mac host: the app's main loop, window, quit and performance report are now this project's own code. Quitting saves the
  settings, stops the sound, waits for a save in progress and for the GPU, as before. With `RECOMP_FPS_LOG=1` a new
  `[perf] frames:` line gives frame-time percentiles and stutters every 10 s; `RECOMP_FRAME_CSV=<path>` writes every frame's time.
- Going back from full screen to a window no longer leaves the window floating above other apps.
- Graphics: the Metal renderer, its shader translator and the picture effects are now this project's own code, written from
  behaviour descriptions. The picture should look the same.
- Graphics: on the first start (no shader cache yet) draws now wait for their new shaders instead of being left out, within a
  budget of 200 ms per frame, so nothing goes missing while shaders are built. `RECOMP_MTL_COMPILE_WAIT=<ms>` changes the
  budget; `0` brings back skipping.
- Graphics: when the per-frame staging memory and its spare buffers are full, the renderer now waits for the GPU and continues
  instead of leaving work out (a short hitch instead of a missing picture).
- Graphics: repeated draws that differ only in their constants are batched again (instancing, `RECOMP_VK_INSTANCE=0` turns it off).
- Graphics: the pushbuffer executor's parts that came from other ports (raw batches for the renderer, the vertex-program
  interpreter, off-screen culling, flips and software methods) are now this project's own code. The picture should look the
  same. `RECOMP_CULL=0` turns culling off, `RECOMP_CULL_CHECK=1` checks every culled batch.
- Quitting waits until the game has finished writing its files (a save in progress), at most 5 s.
- Performance overlay: with `NFSU2_FPS_COUNTER=1` the counter can again be turned off with Cmd+Option+F.
- Shader cache file: new format (`NFSU1MTL` version 3), opened for appending and locked against a second copy of the game; a
  damaged end is cut off. The first start after the update builds the shaders again.
- Credits: none of NFSU2Deadware's code is left (its Metal patches were replaced by our own renderer and effects), so its license
  file and credit row are removed; the README still thanks LeoDeadware for starting the Mac work and for the idea of building the
  game on the player's Mac. The old patch folder `docs/upstream-patches/` is gone; `docs/PORTING.md` tells how `engine/` was made.

## 0.1.4 (2026-11-28)

- Settings menu: removed the Motion Blur setting. It had no effect in this game.
- Installed an earlier version? Open the new installer and choose **Rebuild**: it does not ask for the disc again, and
  your saves and settings stay.

## 0.1.3 (2026-11-25)

Renderer and build fixes found in the Harry Potter Prisoner of Azkaban port, brought over. For players:

- Graphics: depth is now clamped per pixel and geometry outside the clip range is culled per pixel, so far-away or very close
  surfaces no longer show stretched or missing pieces.
- Graphics: stencil operation 0 is now "zero", not "keep" (shadows and masks use it); the alpha test uses the rounded 8-bit
  alpha, as the Xbox does (fewer flickering cut-outs); surfaces facing away from the eye are no longer lit with a flipped normal.
- Graphics: a polygon offset slope and the fixed-function drawing path (immediate and vertex-by-vertex draws, vertex colours,
  points and lines) now follow the Xbox. NFSU1 does not use those draws on the menu or race route, so you will not see a change
  there; they only matter to other games.
- Faster first start: shaders are compiled with Metal Shading Language 3.0, which compiles much quicker than the default
  (fewer stalls the first time a new effect appears).
- Build: the translator no longer keeps false function entries found in data, a stub check reads past a section's end as data,
  and a new scan tool finds code reached only by an address constant. For this game the result is unchanged (13,009 functions,
  36 stubs, none real code).
- Nothing changes in the controls, saves or settings. Installed an earlier version? Open the new installer and choose **Rebuild**;
  your saves and settings stay.

Technical details:

- Renderer fixes from the PoA xemu audit: per-pixel depth clamp, clip-range pixel cull, stencil op 0 = ZERO, rounded 8-bit alpha test, no FF normal flip (env switches `RECOMP_MTL_ZCLAMP_PIXEL=0`, `RECOMP_MTL_ZCULL=0`, `RECOMP_MTL_STENCIL_ZERO=0`, `RECOMP_ATEST_ROUND=0`, `RECOMP_FF_FLIP_NORMALS=1`).

Backports from the Prisoner of Azkaban port:

- Disassembler: a call target that splits an instruction is dropped when its only callers are in bodies decoded out of data
  (`_prune_data_call_targets`, which this tree did not have yet, with its tests). No change for this game: `functions.json`
  is identical (13,009 functions).
- Kernel: `ExQueryNonVolatileSetting` answers `XC_FACTORY_AV_REGION` (0x103) as NTSC-M (0x00400100), matching the NTSC-U
  disc. The game does not query it in a 60 s run; the answer is only there for titles that do.
- Metal: shaders compile as MSL 3.0 (`RECOMP_MTL_LANG=<major>.<minor>`, `0` = Metal's default); the `[hitch]` log line counts
  pipelines. The log says `shader language 3.0`, no `shader failed`.
- New `tools/immscan.py` (with `seedcheck.py`, `sigmatch.py`): functions referenced only by an immediate. 331 hits, all C++
  exception-handler thunks (see docs/PORTING.md 3e); none seeded.
- NV2A pushbuffer executor: inline and `SET_VERTEX` batches in fixed-function mode are transformed like array batches
  (`RECOMP_INLINE_FF=0` restores the old rule), `SET_VERTEX_DATA4F(3)` diffuse is used, 1-vertex point and 2-vertex line batches
  are kept. NFSU1 never issues such a batch on the menu/race/pause route, so its rendering does not change.
- `tools/stubcheck.py`: bytes past a section's raw size count as data (zero fill). Still 36 stubs, 0 real code.

## 0.1.2 (2026-11-24)

Engine fixes from the Harry Potter Chamber of Secrets port:

- Renderer: textures with border addressing get the stage's own border colour (the fragment shader returns
  `SET_TEXTURE_BORDER_COLOR` outside [0, 1]); Metal samplers only have black or white borders.
- Controller: **LB is White, RB is Black** (they were swapped; as on the original controller and in xemu). The keyboard keeps
  Q = White, E = Black. A press shorter than one of the game's frames is still seen, and held for at least two reads.
- Runtime: the file handle table is locked (two threads opening files at once could share a slot); a read on a handle that
  was just closed ends the file instead of failing as a disc error; an event set hands the CPU to the thread it wakes, as
  on the Xbox (a lost wake-up hung CoS at a loading screen).
- Renderer: no copy of a render target that stays bound on a stage no shader reads (CoS: 24 -> 60 fps).
- Log: one `[metal]` line each for border addressing, W-buffer depth and fog-unit use.
  NFSU1 uses no W-buffer depth; its fog is linear with params 1, 1 (factor = coordinate, as drawn
  already), so the CoS fog unit is not ported.
- Lifter: **79 missed functions seeded** that were empty stubs. The lifter gives every jump or call target it did not
  find as a function an empty body (a bare `ret`); 41 of this game's 77 such stubs were real code, many of them a function's
  shared exit (`pop edi; pop esi; ret`), so the caller got its stack and registers back wrong (in CoS this froze the game).
  `tools/stubcheck.py` classes every stub; `tools/relift.sh` and `tools/build_release.sh` fail when one is real code.
- Runtime: a skipped wild indirect call at a site that pops its own arguments (`add esp, N` after the call) pops only the
  return address (esp was left N bytes high). Reads, writes and waits hold their object, so a close on another thread
  no longer frees it in use; a handle closes once; reads and writes at an offset are one `pread`/`pwrite` (two threads on
  one handle got each other's bytes); handle tokens are handed out next-fit; 65536 handle slots and 256 timers. A Ke
  object shadow whose memory now holds the guest's own event is dropped. A heap request larger than the heap is refused
  (it rounded to 0).
- Input: the app no longer aborts when a controller disconnects. sdl2-compat keeps its pad list without a lock, and the
  game's thread looked for pads again while the main thread did the same. Pads are now opened and closed on the main thread
  only; the game's thread just reads them (from the CoS port). Dev: `NFSU2_PAD_HOTPLUG_TEST=<ms>` attaches and detaches a
  virtual pad that often.

## 0.1.1 (2026-11-23)

- Lifter: x87 80-bit operands (`fld`/`fstp` of a 10-byte value) were read as 4-byte floats and not stored at all. The C
  runtime's asin/acos load π/2 that way, which in the Harry Potter Chamber of Secrets port turned the player 90° when the stick
  pointed straight along an axis. Now converted exactly (`recomp_ld_f80` / `recomp_st_f80`); 12 loads in this game.

## 0.1.0 (2026-11-19)

First release: the Xbox USA disc of *Need for Speed: Underground*, built on the player's Mac.

- Base: nfsu1-sw `d597e08f` (v0.4.0) with nfsu2-ios's Apple host and Metal renderer (`85d2cbf`).
- The NFS Underground 2 port's engine changes that don't hook NFSU2's own code: NFSU2Deadware's Metal patches (resolution scale up
  to 4x, FXAA, anisotropic filtering, full mip chains, bloom, ambient occlusion, gamma, motion blur, pacing, pad input without
  focus); not its HD textures and translation, nor its NFSU2-only hooks (120 fps, draw distance, car LOD, HUD mover).
- 60 fps races (nfsu1-sw's flip-interval wrapper), Hor+ 16:9 (nfsu1-sw); on 16:10 screens the whole picture with thin bars by
  default (Display > Picture: Fill cuts the sides).
- In-game settings menu (Back + Start, F1 or Cmd+,), the same as the NFS Underground 2 port's: Display, Graphics, Audio, Input
  and Advanced pages, live where the engine allows (Picture, Frame Rate and Keyboard as Controller at the next start, marked
  "restart"), Reset page, Quit Game. The game's Options > Camera rows (nfsu1-sw's) work on Metal and share their values with it.
- Everything the port is built from is in the repository (`engine/`): no download at build time.
- The app keeps everything in `~/Library/Application Support/NFS Underground`; logs in `logs/`.
- Installer DMG (no game code): imports the disc image, checks `default.xbe` by its section digests (images differ in a few
  media-patched bytes), lifts and compiles the game with Apple's Command Line Tools, puts the app in Applications. macOS 15+.
