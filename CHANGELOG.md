# Changelog

## 0.2.6 (2026-12-27)

This update adds settings for the picture and the sound. It also fixes a stop on a black screen during movies. The game plays as in 0.2.5.

### Game

- Fixed: the game could stop on a black screen in a movie.

### Settings

- New: **Sharpening**, **Saturation**, **Warmth** and **Mute**. The picture and the sound stay as they were until you change them.
- New: **HDR**, for screens that can show it. It is experimental and off.
- Changed: some settings have new names. **Picture** is now **Aspect Ratio**, **Effects** is **Bloom**, **60 fps** is **Frame Rate**. What you chose stays.

### Installer

- Fixed: if the new app cannot be copied completely, for example because the disk is full, the old app comes back.

### Technical

- Changed: parts of the engine are written again, and the port uses the newest shared code of the porting kit.
- Changed: the project is now under the MIT license, except xemu's sound chip files (LGPL-2.1-or-later).

### Good to know

- The first start after the update prepares the graphics again and can take a little longer.

## 0.2.5 (2026-12-24)

### Fixes

- Enter is only the A button now; it also pressed Start and could open the pause menu. Start is P. Keys you changed stay.
- Changing Picture no longer shows a stretched frame.
- A settings change that could not be saved is tried again when you quit.

### Improvements

- Less work for the graphics chip where smoke, fire or menus cover the screen, most of all at a high Resolution Scale.
- Installer: Rebuild and Remove in a copied install no longer touch the files of the original.

### Technical changes

- The engine, settings menu, installer and tools now come from one shared code base (porting-kit), the same in all Xbox ports.
- The game's code is translated by the newer translator, which follows the Xbox processor more exactly.
- The game's memory is laid out the same way at every start.
- Environment variables have new names (docs/PORTING-nfsu.md). The installer renames the keys in an existing `settings.ini` and keeps the old file.

The first start after the update prepares the graphics again and can take a little longer.

Already installed? Open the new installer and choose **Rebuild**: it does not ask for the disc again. Your saves and settings stay.

## 0.2.4 (2026-12-21)

Shared engine fixes from the Harry Potter and the Sorcerer's Stone Xbox port. Installed 0.2.x? Open the new installer and
choose **Rebuild**: it does not ask for the disc again, it translates the game again (the register model changed), and
your saves and settings stay.

### For players

- **The mouse pointer is hidden over the game at once**, also with a still mouse after the start; it shows only
  while the settings menu is open (checked full screen; a window and Cmd+Tab back are covered by the code and tests).
- **Resolution Scale names what you get**: each step shows its size and tier ("3x  1920×1440  2K", "2.5x  1600×1200
  Full HD"), and the help says which step is best for your display.
- **Resolution Scale starts at the best step for your display** when you have not chosen one (it was 4x on every Mac),
  but never above 7x, the highest step measured smooth at 30 fps on an M1 Pro. A step you chose stays. Reset all goes
  back to the display's step.
- The window's title is "NFS Underground" (it was "NV2A (Metal)").
- **Installer**: the porting kit's newest installer (the one of the Harry Potter port); the new app replaces the old one,
  your saves and settings stay (checked: an install of 0.2.3 with changed settings and a save, rebuilt with 0.2.4).
- **settings.ini keeps only what you changed**: a setting you never touched follows its default, so a better default in a
  later version reaches you; a setting set back to its default leaves the file.
- **The pointer hides only over the game's picture**: in a window it stays visible over the menu bar and other windows.
- **Installer**: Finish cannot be stopped half way (the Stop button is off in the last step), and the installer will not
  replace the app or move settings while the game is running (it asks you to quit it, and waits at the end of the build).
- Races and pictures are unchanged: the seeded race is identical to 0.2.3 step by step at 30 fps and with the 60 fps tweak,
  and the race pictures are byte-identical at 30 fps. Frame times in the checked race are the same as 0.2.3 (NFSU had no
  stutter of its own there).

### Technical

- **Lifter**: div/idiv read the divisor first, divide at 8/16 bits and report a zero divisor or an overflow instead of
  crashing; CL shifts and rotates by a count that masks to 0 change nothing; rol/ror/shift CF; byte-wide mul/imul; movsx
  from bp/sp; CF/OF liveness across jumps. Lifter tests 595 passed, 0 failed.
- **Guest registers in one thread-local block** (`RecompCpu`): one thread-local access per function instead of one per
  register. `build_release.sh` and the installer lift again when the generated code is older.
- **Kernel/runtime**: KeTickCount only moves forward; GPU semaphore writes checked, atomic; APU flags atomic; a Mach port
  leak in `GlobalMemoryStatusEx`; the event hand-off holds a reference; the pad replay loader checks every row.
- **Stutter fixes** (no change seen in NFSU): DPCs after the ISR, OHCI immediate passes, NtSetEvent hand-off, guest-lock
  cancellation, the dispatcher clock every 256th call; `RECOMP_HITCH_PROF` and `tools/hitch_report.py` for diagnosis.
- **Renderer**: PROJECT3D divides by q, bump-environment stages and signed texture channels (HP1's lake). NFSU never uses
  them (counted: 0 of 22 million stage set-ups).
- Details and evidence: `docs/PORTING-nfsu.md`, "Backport from Harry Potter and the Sorcerer's Stone".
- **Settings menu and installer from the HP1 port**: the kit's `overlay/` (pointer hook `overlay_host_cursor`, display
  pixels, `resolution_scale`, held direction latched on a zone change, `overlay_set_stick_range`, `sdl2_key_test` in
  ctest); the installer's schema 2 (`games[]`, one game `nfsu1`), the probe's `game_id`, Remove also clears `cache/`.
  The Mac host reads the display's native pixels before the settings; `RECOMP_NOTCH` (the old `NFSU2_NOTCH` still works).
  Details: `docs/PORTING-nfsu.md`, "Overlay and installer from the HP1 port".
- **HP1's engine review and shared UX fixes** (HP1 PORTING 3w, 3x): lifter: a shift or rotate by CL that masks to 0 keeps
  the previous setter's flags (0 such sites in NFSU's lift; the relift is byte-identical); KeTickCount strictly forward
  with a 64-bit count; the GPU span check starts RAM at a fixed page; the NtSetEvent hand-off ends only on a waiter the set
  found blocked; the hitch profiler's limits follow the flip period (and `NFSU2_FPS_LIMIT`); texture decoders for
  0x3A-0x3C, G8B8 and R6G5B5 (`nv2a_texel.h`); a log line when signed channels are read unsigned; pad-row tests for a CR.
  Overlay core, its tests and the installer sources are HP1's (main f35becf); `install_steps.sh` got the running-game
  guard and a whole Finish by hand. Under CPU load (2x the cores busy) the seeded race stays identical: NFSU does not have
  the APU wall-clock split found in the Chamber of Secrets port. Details: `docs/PORTING-nfsu.md`, "HP1 engine review and
  shared UX fixes".

## 0.2.3 (2026-12-20)

Installed 0.2.x? Open the new installer and choose **Rebuild**: it does not ask for the disc again, and your saves and
settings stay.

### For players

- **Smoother in busy scenes**: the part that prepares each draw for the Mac's GPU does less work per vertex. Same picture,
  same game. (Measured: the per-draw culling test went from 0.97 to 0.75 microseconds.)
- Races and pictures are unchanged: the seeded race is identical to 0.2.2 step by step. Play-tested on
  2026-12-20: no issues.

## 0.2.2 (2026-12-19)

Fixes from the FlatOut port, which took this port's engine and fixed shared code. Installed 0.2.x? Open the new installer
and choose **Rebuild**: it does not ask for the disc again, and your saves and settings stay.

### For players

- **Settings menu**: three parts with a frame on the active one: the sections, a section's settings and the Exit Game /
  Close Menu buttons. **LB** (Q) jumps to the sections, **RB** (E) to Close Menu, **B** (Esc) goes back one level and
  closes the menu from the sections. The mouse pointer shows only while the menu is open.
- **Sound**: the loudest race moments are no longer squashed (the output limiter was a -6 dBFS curve over everything; it
  is now straight up to 80 % of full scale and compresses only above it): race peaks are 3 to 6 dB higher and the race
  about 1 dB louder on average, quiet parts the same.
  Volume changes and pitch are smoother (volume ramps over each 32-sample frame, a Hermite resampler), looping sounds play
  their last sample on every lap. Heard in the play test (2026-12-19): no fault.
- Races and pictures are unchanged: the seeded race is identical to 0.2.1 step by step at 30 fps and with the 60 fps
  tweak, and the race pictures are byte-identical.
- **Installer**: the footer says how to get the Command Line Tools.
- **Play-tested** with a pad on 2026-12-19 (the new settings menu, races, sound): no glitches.

### Technical

- **Lifter**: cpuid, fcmovcc (11 float min/max helpers were cut short), x87 unordered compares and NaN, lahf after
  fcomi, comiss NaN, lock xadd flags, jump tables with a null slot 0, ZF joins read the saved result (14 functions),
  fprem/fprem1/fxtract/fscale, two never-taken join shapes, per-thread KPCR Irql/DpcRoutineActive (the 20 `[IRQLBUG]`
  warnings of every run are gone), function starts after `push ecx`, lone int3 padding and `mov edi,edi` before switch
  tables. Function count 13,016 -> 12,948 (72 false starts gone, 3 seeded and 1 they reach); 17 stubs, none real code.
- **Seeds**: three EAGL resource handlers registered by name (0x1717D0, 0x1735C0, 0x1765E0), found by `immscan`'s new
  `push func; push "name"` scan.
- **Kernel**: thread objects for `GetExitCodeThread`, setjmp buffers of returned frames dropped, `MEM_COMMIT` on 16 KB
  pages, `PhyGetLinkState` reports no link, file buffers in extended memory, heap physical-address tag for the APU, a
  refused dashboard launch returns to the title.
- **Renderer**: viewport constants 58/59, the colour clear in the surface's format, a render target the title overwrites
  is dropped; the title's scan-out gamma ramp is applied (NFSU loads only identity ramps: no change); debug tools.
- **APU**: the stereo downmix of the Xbox (no dry reverb bin, 3D bins at the canceller's level) with **LFE kept**: NFSU
  sends three movie sounds to LFE alone. `RECOMP_APU_BIN_STATS=1` logs mix bins and voice routes. The guest-visible voice
  position is unchanged.
- **Tools**: `stubcheck` alias/table/data classes; `publish_check` NUL-separated, case-blind, fails when git fails; a
  lifter fix for `_cf` after fcmovcc found in review.
- Details and evidence: `docs/PORTING-nfsu.md`, "Backport from FlatOut".

## 0.2.1 (2026-12-17)

Fixes and tools from NFS Underground 2 0.2.0, which shares this port's engine, lifter, renderer, settings menu and
installer. Installed 0.2.0? Open the new installer and choose **Rebuild**: it does not ask for the disc again, and your
saves and settings stay.

### For players

- **Bloom + AO is removed** from Effects (now Off or Bloom). Its ambient occlusion is a picture effect of this port, not
  of the game, and it shaded flat road in hard, straight grey bands, under overpasses and along the road (the same fault
  NFS Underground 2's play test found). A saved Bloom + AO becomes Bloom.
- **Installer**: the update screen's changelog scrolls and shows wrapped lines whole; Remove with "delete my saves" no
  longer leaves an empty folder.
- Races, physics and pictures are otherwise unchanged (checked step by step against 0.2.0, below).
- **Play-tested** with a pad (Quick Race circuits, drift, drag and Career, 2026-12-17): no glitches. With the 60 fps tweak
  on an M1 Pro, 3x stays at 60 fps; 4x dips to about 50 fps when many lights or particles are on screen. The Resolution
  Scale help and the README say so.

### Technical

- **Lifter: flag joins.** A conditional jump reached from paths that set the flags with different instructions or widths
  (`cmp` of 8 and 32 bits, `test` of 8 and 32 bits, `xor` against `cmp` or `add`) lifted to a fallback that was never
  taken. Each path now hands over the flags it set, or the compare snapshot is read; a join that still has no answer is a
  lift-time warning (none on this disc). On NFS Underground this changes 3 of 13,016 functions: a race-start cue choice
  (`sub_00045D90`), a toggle that also mirrors a pair of vectors in a car's frame (`sub_000837D0`, an event handler) and
  the USB library's transfer completion (`sub_001EF455`). None of them ran in the checked routes (boot, menus, the
  Customize garage, Quick Race), and the race is identical to 0.2.0's step for step (`docs/PORTING-nfsu.md`, "Backport from
  NFS Underground 2"). Lifter tests: the 16 new ones pass; 11 older ones fail as before.
- **Proof and debug tools** (off unless set): `NFSU1_PAD_RECORD` / `NFSU1_PAD_REPLAY` (pad 1 by game step in menus, by race
  step in a race), `NFSU1_SHOTS` (pictures at race steps), `NFSU1_FREEZE` with `NFSU1_DEBUG_CTL` (hold a race at a step,
  redraw the last frame, per-draw views and overrides). The engine also carries NFS Underground 2's speed-blur switch
  (off; drawing only).
- **Disc reader**: the image is opened unbuffered; Python 3.14's 128 KB read-ahead hid a short read
  (`test_short_read_after_open` failed on 3.14 and 3.15, passes now).
- **DMG check**: says why when the DMG cannot be mounted.
- Checked and not needed here: NFS Underground 2's HUD fixes (this port's HUD already sits at the screen edges and follows
  a Picture change in a race), the About line and the Resolution Scale help (both fit at 960x720).

## 0.2.0 (2026-12-15)

The port moves to the porting kit's installer and settings menu, runs races at the Xbox's own speed, and most of the code
that came from other ports is now written again as this project's own. Installed an earlier version? Open the new installer
and choose **Rebuild**: it does not ask for the disc again, and your saves and settings stay (see "Installer").

### Documentation

- A new README: the game, the port, screenshots of races, drift, drag, the installer and the settings menu, what you need
  (Mac, macOS, Command Line Tools, disk, memory), measured performance, and how the port works.

### Installer

- New installer app (the porting kit's, the same in every port of this series): drop the disc image or the game's folder on
  its window, it shows what it found (game, region, whether this port can use it) before anything is written, you can
  change where the app, the game's files, the saves and the logs go, and it shows each step. You can stop at any moment;
  it then removes what it wrote. Opening it again offers Rebuild, Remove or information about the installed game.
- The installer keeps a list of what it made (`install.json`) and where things are (`paths.ini`) in the game's folder, so
  Remove takes away exactly that and the shader cache, and keeps your saves and settings unless you tick the box.
- Saves: the game's saves are now in `saves/xboxrecomp/UDATA` (and `TDATA`) next to the other save data. An update copies
  your old ones there (copies, never moves, never over a save that is already there).
- Settings from earlier versions are carried over; the old frame-rate line is dropped (see "Game clock").
- Long steps show that they are working: each step shows its own bar and percent and how long it has been running (a
  clock that ticks every second), and the overall bar moves inside the step. "Translate the game code to C" reports the
  phase it is in and the functions done of the total, "Compile" the files compiled of the total.
- **Show details** now opens a live list of what the installer is doing (step starts and ends, the translator's and the
  compiler's messages), also after Done or after a failure.

### Settings menu

- **No setting needs a restart.** Picture changes at once, also in a race. 60 fps changes at once in the menus; changed
  during a race it starts with the next race, so a race never changes its step half way. Checked: a switch in the menus gives
  the same picture (to the pixel) and the same race (step for step) as starting with that setting.
- **Resolution Scale** now goes 1x, 1.5x, 2x, 2.5x, 3x, 4x, 5x, 6x, 7x, 8x (was up to 4x); **Detail Distance** adds 6x and
  8x. Above 4x needs a fast Mac: 8x holds 28 fps on an M1 Pro (see Known issues).
- New **Detail Distance** (Graphics: Original, 2x, **4x**). The game swaps buildings, trees, signs and cars to simpler models,
  or hides small things, when they look small on the Xbox's 640x480 screen; at a Mac's resolution those swaps showed as
  objects that "light up" or change as you drive up to them. 4x keeps the detailed models four times as far. Drawing only:
  the race is the same step for step (checked), and no slowdown was measured.
- **Picture** is now 4:3 (the Xbox's own), 16:9 (the default) or **Screen** (this display's shape, up to 16:9). The game is
  drawn at that shape: the wider view, the race display and the menus all fit it, so a 16:10 Mac fills its screen with no
  bars and nothing is cut off. The old Fill zoomed the 16:9 picture and cut its sides (the lap times, the standings, the
  speedometer and the pause menu lost their edges); it is gone, and a saved Fill becomes 16:9.
- The help under the settings now always shows in full: its panel grows to fit the longest text of the section (it dropped
  the lines past the fourth). The About text is spread over its three columns.
- The FPS number is green at the game's own 30 and above (it was red at 30), yellow below 29, red below 24.
- Effects now start Off, the Xbox's own look; Bloom (the glow on bright lights) is one step to the right. A value you
  saved earlier stays.
- New settings menu over the game (the kit's, drawn on Metal): Graphics, Sound, Controls, Tweaks, Other and About, a pad and
  keyboard diagram, a test for the controller and the keys, and **Exit Game** / **Close Menu** at the bottom. It opens with
  Back + Start, F1 (fn+F1 on a MacBook) or Cmd+,.
- Master Volume now starts at 100 %, the game's own level (it was 50 %); a value you saved stays.
- Display mode: going back to a window from full screen gives the window its normal size again (it stayed nearly as big as
  the screen).
- Help texts corrected for Square Pixels (the scene does not change, only the sharpness), Gamma (Warm is also darker) and
  Show FPS. Every row is proven or marked in `docs/settings-audit-nfsu.md`.
- Controls: the Back + Start chord that opens the menu no longer reaches the game (before, the first of the two buttons
  could). Back or Start alone reaches the game 0.12 s late, or at once when let go sooner.
- The list now always ends above the help panel and scrolls so the row you are on is fully visible. In Controls the lines
  of the key table at the bottom could not be reached; fixed (also when the window is resized).
- The controller test can be left with the pad: hold **B** for one second (a short press still only lights B in the
  test). Esc, a click and Back + Start work as before. The test and the row's help say so.
- Game files, Saves and Logs say "Opened in Finder. It is behind the game window." in the menu; their help tells you to
  press Cmd+Tab to see the window.
- Show FPS: no black box any more, only the digits with a thin dark outline. New rows **FPS Corner** (top left, top right,
  bottom left, bottom right) and **FPS Size** (small, medium, large; medium by default, large is the old size). Help: the top
  number is the frames shown each second, the bottom one the slowest frame of that second in milliseconds.
  `RECOMP_FPS_LOG=1` also logs what the counter shows.

### Pause

- Opening the settings menu while driving in a race pauses the game: the menu sends one Start press, so the game shows
  its own pause menu and the race timer stops. That pause menu stays when the settings menu closes; press Start to drive on.
- No press is sent when the race clock is not running (before the green light, the game's own pause, the results) or outside
  a race, so it can never un-pause the game or skip a screen. **Limits:** the game keeps running behind the menu before the
  green light and in the last seconds of a drag race (the game ignores the press there).

### Game clock

- Races now run exactly like the Xbox, at any Mac speed. Every game step gets the Xbox's frame time (two NTSC vblanks,
  1001/30000 s) and the picture changes every two display refreshes, so the step sequence, the game's speed against the
  clock and the race timer match a console that never misses a frame. Before, each step took the Mac's measured frame time,
  so the physics changed with the frame rate and with every hitch. A late frame is caught up with whole steps; a stall of
  more than four steps pauses the game instead of speeding up afterwards. With a fixed seed, two races are bit-identical in
  every car, also with the Mac stalling (`docs/PORTING-nfsu.md`, "Game clock").
- The game's clock reads during a race follow the steps too, so wall time cannot change a race through effect seeds or timers.
- The Frame Rate row is gone (races always run at the Xbox's 30 fps). New Tweak **60 fps** (off): races at 60 fps with a
  constant shorter step; this changes the game (cars handle about 1 to 3 % differently), experimental. An old
  `fps=60` / `NFSU2_FPS_CAP=60` line in `settings.ini` is dropped on update: the old 60 was not the original game.

### Smoother picture

- Every frame now stays on screen for the same time: 4 refreshes of a 120 Hz display at 30 fps and 2 at 60 fps. Before, 1
  frame in 5 at 30 fps was shown a refresh early or late (a light judder). Frames appear about 9 ms later than before.
- On the first start (no shader cache yet) draws now wait for their new shaders instead of being left out, within a budget of
  200 ms per frame, so nothing goes missing while shaders are built. When the renderer's per-frame memory is full it waits
  for the GPU and continues (a short hitch instead of a missing picture). Repeated draws are batched again (instancing).
- The shader cache file has a new format: the first start after the update builds the shaders again.

### Own code

The parts that came from other ports were removed and written again from descriptions of what they do, by someone who had not
seen the old code. The picture, the speed and the controls should be the same. How, with the checks: `docs/PORTING-nfsu.md`.

- **Renderer and picture effects:** the Metal renderer, its shader translator, gamma, FXAA, bloom and ambient occlusion.
- **Mac host:** the app's main loop, window, full screen, quit and performance report. Quitting saves the settings, stops the
  sound, waits for a save in progress (at most 5 s) and for the GPU. With `RECOMP_FPS_LOG=1` a `[perf] frames:` line gives
  frame-time percentiles and stutters every 10 s; `RECOMP_FRAME_CSV=<path>` writes every frame's time.
- **Kernel:** the guest kernel and timing code (locks, threads, events, timers, vblank pacing, interrupts, memory, files).
- **Executor:** the part that reads the game's graphics commands (raw batches for the renderer, the vertex-program
  interpreter, off-screen culling, flips). `RECOMP_CULL=0` turns culling off, `RECOMP_CULL_CHECK=1` checks every culled batch.
- **USB and pad:** the controller model, with two pads, hotplug and the pad script.
- Credits: none of NFSU2Deadware's code is left, so its license file and credit row are removed; the README still thanks
  LeoDeadware for starting the Mac work and for the idea of building the game on the player's Mac. The old patch folder
  `docs/upstream-patches/` is gone; `docs/PORTING-nfsu.md` tells how `engine/` was made.

### Fixes

- Performance overlay: with `NFSU2_FPS_COUNTER=1` the counter can again be turned off with Cmd+Option+F.
- Going back from full screen to a window no longer leaves the window floating above other apps.
- Quitting waits until the game has finished writing its files (a save in progress), at most 5 s.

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
  exception-handler thunks (see docs/PORTING-nfsu.md 3e); none seeded.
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
