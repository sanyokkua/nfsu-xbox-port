# Settings audit (NFS Underground, Xbox, Mac port)

One line per row of the settings menu (`games/nfsu/options.cpp`, plus the rows the kit's core adds). The
rule it is checked against: a setting may only make the game better, never worse; what cannot be proven is off by
default and marked experimental or hidden; the original stays; choices rise from left to right, the original, off or
lowest first. Status words: `proven`, `partly` (what is missing is named), `not proven`. Audited 2026-12-15 on the build that became 0.2.0 (About still showed v0.1.4 then),
with the fixes listed in section 5, Apple M1 Pro (3456 x 2234 panel), macOS 27.

The keys below are the names since the move to the porting kit's shared code (2026-12-24, `docs/PORTING.md`); the evidence was
taken with the names of its day. File names `nfsu1_*.c`, `engine/src/...` in the evidence are those of 0.2.4 and before: the
game's part is now in `games/nfsu/`.

## 1. Method

- **Throwaway HOME** for every run (`NFSU1_PLAYER_DIR`, `RECOMP_GAME_DIR` on a copy of the disc), one game at a time.
- **A static race frame.** A scripted Quick Race (Olympic Square, Golf GTI, 4 racers) with the pad script cut after the
  menus. The race starts about 48 s after launch. `NFSU1_OVERLAY_SCRIPT` opens the settings menu at 60 s while the car
  is driving: log `[pause] menu opened while driving ... Start sent`, then `the game is paused`. The game keeps its
  own pause menu on the screen and re-draws the same frame, so a row can be changed and the frame compared.
- **One row per probe:** `open`, `down` n times, `left` / `right`, `close`, 2.6 s later `shot` (`NFSU1_OVERLAY_SHOT`:
  the presented frame, menu closed, 3456 x 2234, effects included). Every change writes `[overlay] <row> = <value>`.
  Then the row is put back and shot again: the **control**. Six controls against the first 4x shot differ by 0.00 to
  0.09 (mean absolute difference per channel, 0-255), at most 0.1 % of pixels by more than 12. Two shots of the paused
  frame 6 s apart: 0.00. So every difference below is the row's own.
- **Numbers:** `diff` = mean absolute difference per channel against the control; `>12` = share of pixels with a
  channel changed by more than 12; `bright` = change of mean brightness (0-255); `edge` = mean gradient magnitude
  (sharpness; the control is 4.775).
- **Cost:** a second run holds each state 21 s in the same paused frame; the `[gpu]` line (GPU execution per frame,
  last full 10 s window) and the `[perf]` frame times are read. Noise: the same state measured 7.59 ms at the start
  and 8.66 ms at the end, so read it as plus or minus 1 ms.
- **Keys and pads:** no physical pad was at hand. The pad test used the kit's injected pad (`NFSU1_OVERLAY_PAD`); the
  keyboard test posted key events to the game's process (`CGEventPostToPid`).
- Evidence is stats and log lines; no images are kept in the repo.

## 2. The rows

Default `=` original means the default is what the Xbox game did. `Order` is "left to right rising": yes for all
(`row_order_problem` in `nfsu1_table_test`, and read by hand: original, off or lowest on the left).

### Graphics

| Row (key) | Choices, default, order | Code | Proof | Default vs original; cost and risk | Status |
|---|---|---|---|---|---|
| Display mode (`RECOMP_FULLSCREEN`) | Window, **Full Screen**; rising | `nfsu1_options.cpp: apply_display` -> `overlay_request` -> `mac_main.c: overlay_host_fullscreen / apple_set_fullscreen` (`apple_window.m`); at start `main()` reads the variable | Full Screen: drawable 3456x2234. Started windowed (`RECOMP_FULLSCREEN=0`): 2560x1440. Live: `[apple] full screen off`, back: `full screen on`. **Bug found:** Window after Full Screen gave 3456x2104, not the 2560x1440 of a started window (fixed, section 5; after the fix `drawable 2560x1440`) | = original (the Xbox filled the TV). F11 not tried (a synthetic F11 does not reach the game) | proven (after the fix) |
| Resolution Scale (`nfsu1x_options.txt` `scale=`, game-owned) | 1x, 1.5x, 2x, 2.5x, 3x, 4x, 5x, 6x, 7x, 8x, each with its size and tier; rising. **First run: the display's best step, at most 7x** (2x if the display is unknown; was a fixed 4x until 0.2.3; section 9) | `nfsu1_options_game.c: nfsu1_option_set -> change -> apply_scale` -> `nv2a_vk_scale_pct`; `nv2a_post.m: nv2a_post_scale_flip` | `[MTL] rendering at 1x / 1.5x / 2x / 2.5x / 4x` per step; edge 3.104 (1x), 3.890 (2x), 4.775 (4x); diff 4.35 / 12.6 % at 1x, 2.18 / 4.9 % at 2x | not the original (1x): better, sharper. GPU per frame 4.65 ms (1x), 5.30 (2x), 7.59 (4x) of the 33.3 ms step, 30.0 fps in all | proven. "Movies stay as they were" not checked. 2026-12-15, steps above 4x: race with AO and Detail 8x, full screen 3456x2234, step logs equal to 1x for 700 steps at 4x, 6x and 8x (`[MTL] rendering at 8x`, sharper shot); GPU p50 6.0 ms / 375 MB (1x), 9.7 / 517 (4x), 20.4 / 707 (6x), 37.8 / 969 (8x, 28 fps: the game runs slower, said in the help). 5x, 7x not run |
| Picture (`RECOMP_SCREEN`) | 4:3, **16:9**, Screen; rising (narrow to the display's own) | host `set_picture_shape` -> `hc_picture_aspect` -> `RECOMP_ASPECT` (4:3 also `RECOMP_WIDESCREEN=0`); `xbox_video_aspect` in the Hor+ view, the race HUD shift, the menu un-squeeze, square pixels and the present area (live since 2026-12-15: `nfsu1_picture_set` -> `xbox_video_set_aspect`; square-pixel surfaces rebuilt on a change) | 2026-12-15, 1728x1117 window on a 16:10 MacBook (drawable 3456x2104), scripted Quick Race, presented-frame shots at race steps 450 and 1200 (pause menu): 16:9 picture 1.778 with bars top and bottom; Screen 1.547 (the display's), thin bars only at the window's sides (the window is wider than the display after its title bar; full screen has none); 4:3 bars at the sides. In all three the race display (laps, times, standings, minimap, speedometer) and the pause menu are whole. 16:9 keeps the exact factors of before (0.75f, 4/3). The old Fill (16:9 zoomed, the sides cut: "Current:" -> "rrent:") is removed; a saved `crop` reads as 16:9 | = original at 4:3; 16:9 and Screen show more at the sides, nothing cut | proven. Live (2026-12-15): switched in the front end, 16:9 -> 4:3 and 4:3 -> 16:9, the race shots equal those of a run started with that shape (difference 0) and the race steps are equal; 4:3 now keeps the widescreen flag on, and the title draws the same frames with it on or off (race and front end, difference 0). Switched mid-race 16:9 -> Screen and -> 4:3: the pause screen and, after resuming, the race display fit the new shape |
| Show FPS (`RECOMP_FPS_COUNTER`) | **Off**, On; rising | `apply_fps_counter` -> `nv2a_mtl_fps_overlay`; `nv2a_post.m: nv2a_post_fps_counter` | On: top-left crop diff 13.57 / 17.7 %, the rest of the frame 0.09 (the control) (0.2.0). 2026-12-15: no box any more, only the digits with a thin dark outline (shots in the evidence folder, 2 corners x 3 sizes). Two numbers: top = frames shown per second (green at 29 and above, yellow below 29, red below 24: against the game's own 30), bottom = the **slowest frame** of that second in ms (white), not an average. Measured, not a target: over a 95 s run (front end 60, race 30) the counter's 92 windows hold 3301 frames, `RECOMP_FRAME_CSV` 3302 flips in the same windows; the peak matches the CSV's longest interval (34 vs 34.0 ms). It shows 30 or 60 nearly always because the step lock and the display pacing really present at exactly those rates (CSV: 30.0 fps race, 60.0 front end); a hitch shows (57, 44, 29, 28 fps and 100+ ms peaks were seen) | = original. Colour fixed 2026-12-15: it was red at the normal 30 fps | proven |
| FPS Corner (`RECOMP_FPS_CORNER`) | **Top left**, Top right, Bottom left, Bottom right; the old place first | `apply_fps_corner` -> `nv2a_mtl_fps_corner`; `nv2a_post.m: nv2a_post_fps_counter` | one shot per corner with the same frame; numbers right-aligned in the right corners; `nfsu1_table_test` (each choice sets the variable) | = original at Top left | proven |
| FPS Size (`RECOMP_FPS_SIZE`) | Small, **Medium**, Large; rising | `apply_fps_size` -> `nv2a_mtl_fps_size`; digit cell = height/240, /160, /120 | Large is the old size (height/120); shots of all three; table test | Medium is smaller than 0.2.0's counter, so less of the game is covered | proven |
| Anti-Aliasing (game-owned `fxaa=`) | Off, **On**; rising | `change -> apply_sampling` -> `nv2a_vk_fxaa`; `nv2a_post.m: nv2a_post_fxaa_on / nv2a_post_bind_copy` | Off: diff 0.29 / 0.7 %, edge 4.948 against 4.775 (more jagged); On restored 0.00 | not the original: better. GPU 7.60 against 7.59 ms | proven |
| Anisotropic Filtering (`aniso=`) | Off, 2x, 4x, 8x, **16x**; rising | `apply_sampling` -> `nv2a_vk_aniso`; `mtl_render.m` sampler (`aniso_log2`) | log per step; Off: whole frame edge 4.478, diff 0.51 / 0.9 %; road crop (x 20-80 %, y 56-76 %) 4.495 against 5.005, diff 0.78; 4x: edge 4.752 (diff 0.05); only 4x and Off were shot, 2x and 8x by log line | not the original: better, slanted road sharper. GPU 7.60 | proven (2x and 8x by log only) |
| Square Pixels (`square=`) | Off, **On**; rising | `apply_sampling` -> `nv2a_vk_square`; `nv2a_post.m: nv2a_post_surface_dims` | Off: diff 0.89 / 1.4 %, edge 4.617; the crop shows the same scene, softer across. The help said "More of the scene at the sides": **wrong**, the view is the same; only the width of the render surface changes (2560 -> 3413 at 4x). Help corrected | not the original: slightly sharper. GPU 7.67 against 7.59 | proven (help fixed) |
| Car Reflections (`reflections=`) | Off, **On**; rising | `apply_reflections` -> `nv2a_vk_cube_maps`; `nfsu1_hooks.c: sub_00016050` switches the six environment-map views off | Off: car area (x 36-64 %, y 59-78 %) diff 5.72 / 21 %, the rest of the frame 0.02; whole frame bright -0.62 | = original (the game draws them). Off is the cheaper choice; no GPU gain measured in the paused scene (7.63) | proven (race only; garage and menus not shot) |
| Detail Distance (`NFSU1_DETAIL_DISTANCE`) | Original, 2x, **4x**, 6x, 8x; rising | `apply_detail` -> `nfsu1_detail_distance`; `nfsu1_hooks.c: sub_0004C0E0` multiplies the scenery size the model choice sees (`nfsu1_detail_size`), and the car table at 0x2047F4 ({120, 45, 20, 0}, 18) is divided by the factor (live) | 2026-12-15, scripted Quick Race (`NFSU1_PAD_STEPS`, seed 1234ABCD), shots at race steps 150-900: x1 against x4, the far cars, lamps and billboards keep their detailed models at x4 (largest frame difference 4.6 of 255, in the far scene only). Step log: all 1544 race steps identical (player car, 8 cars, random numbers). Default boot logs `[detail] distance x4`; `nfsu1_table_test` (live apply, default, order). Heaviest setup (4x scale, Bloom + AO, 60 fps), one run each: GPU p50 9.2-10.7 ms (x1) against 8.9-10.1 ms (x4), p99 under 16 ms, 0 missed vsyncs in both | not the original (x1): better, fewer pops; the swaps still happen, farther out. No cost measured on the M1 Pro; older Macs not measured | proven |
| Gamma (`RECOMP_GAMMA`) | **Original**, Modern, Warm; Original first | `apply_gamma` -> `nv2a_mtl_post_reload`; `nv2a_post.m: load_settings` (curves) | Modern: bright +8.05, diff 8.07; Warm: bright -9.63, diff 9.63 / 58 %, R-B +0.29 -> +7.15; `[post] gamma modern` / `warm`. The help said Warm is "a little yellower": it is yellower **and 17 % darker** (the curve is 2.5/2.2). Help corrected | = original | proven (help fixed). "Movies change too" not checked |
| Effects (`RECOMP_EFFECTS`) | **Off**, Bloom; rising (Bloom + AO removed 2026-12-17: its AO shades flat road in hard bands, PORTING "Backport from NFS Underground 2"; `RECOMP_AO=1` by hand for tests) | `apply_fx` sets `RECOMP_AO`, `RECOMP_BLOOM`; `nv2a_post.m: load_settings` | `[post] ... bloom 0.00` (Off), `ambient occlusion on` (AO); Off: bright -1.81, diff 1.84 / 7.3 %; AO: bright -1.29 against Bloom, diff 1.34 / 2.7 % | the default (Off) is the original look. GPU: Off 8.67, Bloom 8.66, AO 13.42 (about +5 ms for AO) | proven. The default is the owner's choice, see section 6 |

### Sound

| Row | Choices, default, order | Code | Proof | Default vs original; cost and risk | Status |
|---|---|---|---|---|---|
| Master Volume (`RECOMP_VOLUME`) | 0% ... 100% in tens, **100%** (was 50%); rising | `apply_volume` -> `xa2_set_master_volume`; `apu_xaudio2.c: apu_output_safety` (gain, then a soft limiter at 16384) | `RECOMP_AUDIO_DUMP`, 80 s: 0% = RMS 0 for 12 s (seconds 39-51); the same boot audio at 50% and at 100%: RMS 664 / 1314, 814 / 1581, 613 / 1224, 1117 / 2068, 1494 / 2923, ratio 1.85-2.00 (the limiter flattens the loudest peaks, up to 12000 of 32767) | The default was 50 %, half the game's own level; now 100 % = the game's own level. A saved value stays | proven |

### Controls

| Row | Choices, default, order | Code | Proof | Default vs original; cost and risk | Status |
|---|---|---|---|---|---|
| Keyboard as Controller (`RECOMP_KEYBOARD`) | Off, **Without a controller**, Always; rising | `apply_keyboard` -> `overlay_set_keys_mode` (`overlay/input`) | no pad, intro movie: Return posted to the game's process 3 times at 26 s; at 40 s the run with "Without a controller" shows the title screen (the movie was skipped), the run with Off still shows the movie (diff 42 / 85 %); settings.ini `RECOMP_KEYBOARD` round trip and the three mode values in `nfsu1_table_test`; key-to-control map in `input_map_test` | = original (the Xbox has no keyboard; the default only adds). "Always" next to a pad (player 2 on the keyboard) | partly: "Always" was not run with a real pad. README said "after a restart": it is live (corrected) |
| Controls list, pad diagram, "Test controller and keys" (core) | - | kit core `overlay_core.cpp: do_test`, `input_map` | injected pad `south=1`: the diagram lights A, the table row A turns green, "The game receives: A > E-brake; select in menus", sticks 0.00 | - | partly: no physical pad; the wording of the table (the manual's "Complete Controls") is not checked against the game's own controller screen |
| Keyboard keys: Reset to default (core) | action | `do_keys`, `input_map_reset_keys` | `input_map_test` (key swap and reset); the settings.ini after a run holds the default `key.*` lines | - | proven (unit test) |

### Tweaks

| Row | Choices, default, order | Code | Proof | Default vs original; cost and risk | Status |
|---|---|---|---|---|---|
| 60 fps (`NFSU1_FPS60`) | **Off**, On; rising; tag "changes game"; live between races | `nfsu1_steplock.c: init` (mode 30 or 61), `nfsu1_steplock_dt`, flip pacing | section 3 | Off = original. On changes the physics step: cars differ 1-3 %, so lap times can change | proven as a tweak (Off by default, only row in Tweaks, labelled "changes game", help starts "Experimental"); the physics difference measured. Live (2026-12-15): `nfsu1_fps60_want`, taken by `adopt_mode` only outside a race; switched in the front end, the race equals a run started with 60 fps (2055 steps); switched mid-race, no change until the race ends (no `[steplock] settings` line) |

### Other (the kit core's rows)

| Row | Code | Proof | Status |
|---|---|---|---|
| Game files, Saves, Logs: Open | `do_open_game/saves/logs` -> `overlay_request(OPEN_FOLDER)` -> the host's `open` on the main thread | the "Where" line shows the real folder (the throwaway game folder in the run); the Finder window itself was not opened in this audit | partly |
| About | `build_builtin` | shot: title, "v0.1.4", the credits line | proven |
| All settings: Reset to default | `do_reset` | after Gamma Warm, Effects Off, Aniso 2x: Reset gave one `[overlay]` line per row (Display mode = Full Screen, Resolution Scale = 4x, Picture = 16:9, Show FPS = Off, AA On, Aniso 16x, Square On, Reflections On, Gamma Original, Effects Off, Master Volume, 60 fps Off, Keyboard Without a controller), the frame equals the control (diff 0.07), settings.ini and `nfsu1x_options.txt` hold the defaults (2026-12-15; since 0.2.4 Resolution Scale resets to the display's first-run step, section 9, and settings.ini drops the rows that are back at their defaults, section 10) | proven |

## 3. The 60 fps tweak

Check: Off by default, labelled as changing the game, experimental, and the step sizes are the Xbox's at 30 and a
constant 61 at 60 (PORTING, "Game clock: Xbox step lock").

- **Default and label:** the table row is `def` Off, `tweak` 1, `restart` 1, the only row in Tweaks; `nfsu1_table_test`
  pins this. The Tweaks page shows the row with the tag "changes game"; the help starts "Experimental" and says cars
  handle 1 to 3 percent differently. settings.ini after a run holds `NFSU2_FPS60=0`.
- **Step log** (`NFSU1_STEP_LOG`, same seed `NFSU1_SEED`, same step-indexed pad script, doubled for the 60 run):

| Run | Log line | Green steps | `ticks` per step (1/3600 s) | `[perf]` race frames |
|---|---|---|---|---|
| default | `Xbox step lock: ... race 1001/30000 s, 30 fps` | 1529 | 121: 465, 122: 598, 123: 466 (the Xbox's 30-lock) | 30.0 fps, p50 33.33 ms, p99 34.2 |
| 60 fps tweak | `60 fps tweak: every step 61 ticks ... (changes the game)` | 3214 | 61: 3214 (the 61-lock) | 60.0 fps, p50 16.67 ms, p99 17.4 |

- **Physics cost**, same drive, compared at the same simulated time (cumulated ticks), player car: speed within 0.03-0.7 %
  for seconds 1-5, position difference 0.03-0.2 m of 49 m; at 10 s 1.39 m of 107 m (1.3 % of the path); for seconds 6-12 the
  path differs by 0.1-1.6 %. At the wall hit at about 6-8 s the speeds differ by 4-10 % for a moment, and the 30 run
  stopped at 13 s while the 60 run was still at 1 m/s: any contact decides differently. This agrees with the 1-3 % of
  the study. One scripted drive, no Career or replay.
- Verdict: **proven as an experimental tweak.** The kit's "better, not worse" is not claimed for it: it changes the game.

Owner's play test of 0.2.1 (2026-12-17, M1 Pro, pad, recorded): with the 60 fps tweak, Resolution Scale 3x held 60 fps;
4x dipped to about 50 fps with many lights or particles on screen. The Resolution Scale help now says so (it fits the panel,
`nfsu1_table` test).

## 4. Order and help text

- Order: all 16 rows rise from the original/off/lowest on the left; Gamma and Picture keep the original first;
  Master Volume rises 0% to 100%.
- Help text re-read against the proof: corrected for Square Pixels (wrong claim), Gamma (Warm darker), Show FPS (colour).
  Others left: "Movies stay as they were" (Resolution Scale), "Movies and menus change too" (Gamma) were not checked.
- Not in this port, on purpose: a Frame Rate row (the step lock; the 60 fps tweak is the only choice), 120 fps, Draw
  Distance, Vibration, Motion Blur (they hook NFSU2's code; see the header of `nfsu1_options.cpp`).

## 5. Bugs found and fixed on `wip/audit`

1. **Display mode: Window after Full Screen left a window of 3456 x 2104** (nearly the whole screen) instead of the
   2560 x 1440 of a started window. SDL does not know the full-panel window got the whole panel, so `SDL_SetWindowSize`
   changed nothing. `apple_window_resize` now sets the content size and centres the window (`apple_window.m`, called
   from `apple_set_fullscreen`). After the fix: `drawable 2560x1440`.
2. **Square Pixels help was wrong** ("more of the scene at the sides"): rewritten from the measurement.
3. **Gamma help:** Warm is yellower and darker. **Show FPS help:** the number is red at 30 fps.
4. **Master Volume default was 50 %** (half the game's own level). It is 100 % now. Players who already have a
   `settings.ini` keep their value. `nfsu1_table_test` now checks every default by name, `nfsu1_options_test` the
   game-owned ones.
5. **README settings table was out of date** (old page names, "Advanced", Keyboard "after a restart"): rewritten.

## 6. Not proven, and decisions left to the owner

- **Effects default:** changed from Bloom to Off (the original look) on 2026-12-15 after the final review: Bloom is a
  matter of taste (+1.8 brightness), so it cannot be proven "better" and stays one step to the right.
  Resolution Scale 4x, Anti-Aliasing, Anisotropic 16x and Square Pixels are also on by default and are not the
  original; each was shown to look sharper and costs at most 3 ms of GPU time on this Mac.
- Movies (Resolution Scale, Gamma, Effects help claims), the garage and menus for Reflections, F11, the Finder windows
  of the Open rows, the controls wording against the game's own screen, Keyboard "Always" with a pad, any real pad
  (Xbox, PlayStation glyphs: the kit's note), older Macs ("a little slower"), full Career and replays with the 60 fps
  tweak are **not proven**.
- Costs were measured on one M1 Pro, in a paused scene (GPU) and a driven race (frame pacing), with noise of 1 ms.

## 7. Repeat it

`tools/build_release.sh`, then a run in a throwaway HOME with
`NFSU1_OVERLAY_SCRIPT="60:open,61:close,63.6:shot,..." NFSU1_OVERLAY_SHOT=<prefix> RECOMP_FPS_LOG=1` and a pad script that
stops pressing buttons after the menus (the race pauses at the first `open`); 60 fps: `NFSU1_STEP_LOG=<file>
NFSU1_SEED=1234ABCD NFSU1_PAD_STEPS=<script>` with `NFSU2_FPS60=1` against the default. `ctest` (20/20) holds the table,
option and input tests.

## 5. Menu behaviour proven on 2026-12-15 (build with the layout fix)

| Item | Cause | Fix | Evidence |
|---|---|---|---|
| Last rows of a list hidden (Controls: the lines of the key table) | the first list item forced the scroll to 0, so with the 18-line key table the focused lines past the view were never scrolled to; a focus in the footer also threw the scroll back to 0; a window resize did not re-follow | `menu_layout` + `scroll_to_show`; follow every frame the focus is in the rows and after a resize; the rows area always ends where the help panel starts | `nfsu1_table_test` and `overlay_core_test` check every focus of every section at 5 window shapes; the table test fails on the old code (Controls) and passes now; shots |
| Graphics, Car Reflections and below | not reproduced in 0.2.0 code at 2560x1440 or 3456x2234 (the old shot is in the evidence folder); the rows area already ended above the panel there. The same fix covers the resize and footer cases above | same | shots of the last Graphics row |
| Test controller: no way out with the pad | only Esc, a click or Back + Start ended it | hold B for 1 s ends the test (menu stays); a short press only lights B; bar and hint in the test and in the row's help | `test_test_exit_hold`; shots with the bar; **real pad presses: not verified, only the owner can** |
| Open folder rows: no feedback | the Finder window opens behind the full-screen game | footer notice "Opened in Finder. It is behind the game window." for 4 s; help says Cmd+Tab shows it | `test_folder_notice`; shot |

## 8. Rows the FlatOut backport touches (0.2.2, 2026-12-19)

| Row | What changed underneath | Check | Status |
|---|---|---|---|
| Master Volume | the output limiter after the volume is linear to 80 % of full scale (was a -6 dBFS tanh); the volume itself is unchanged | same seeded route as 0.2.1 with `RECOMP_AUDIO_DUMP`, 100 %: quiet parts the same RMS, race 0.7-0.9 dB louder, peaks up to 28898 (were held under 16384), nothing at full scale. 0 % stays silence by construction (gain 0 before a limiter that maps 0 to 0; not run again) | proven by measurement; not heard by a person |
| Gamma | the title's own scan-out ramp is applied before the row's curve | NFSU loads only identity ramps (6 loads, boot to race), so every choice looks as in 0.2.1; race shots byte-identical at Original | proven |
| 60 fps | lifter fixes | seeded race with the tweak identical to 0.2.1 with the tweak for 9,290 steps | proven (unchanged) |
| Every row: navigation | three zones (sections, rows, Exit/Close bar), LB/RB jumps, B up one level; the pointer only while the menu is open | `nfsu1_table_test` (rows zone), `overlay_core_test`; in the game: open, accept, down, RB, LB, B with a shot after each | proven with injected input; not by a person with a pad |

Other rows (picture, filtering, scale, reflections, detail, effects) draw through code the backport did not change in a
way that shows: the five race shots are byte-identical to 0.2.1's.

## 9. Resolution Scale: sizes, the first-run step and its cap; the mouse pointer (0.2.4, 2026-12-21)

The kit's overlay as in the HP1 port (main 39ef497; its PORTING 3v). Code: `engine/src/overlay/nfsu1_options.cpp`
(`scale_row_update`, `scale_default`, `nfsu1_scale_first_run`), `engine/src/nfsu1_options_game.c` (`nfsu1_options_load`),
`engine/src/apple/mac_main.c` (`display_pixels_refresh` before `overlay_settings_load`), `apple_window.m`
(`apple_display_native_pixels`, `apple_cursor_show`).

| Item | Proof | Status |
|---|---|---|
| Base size | frame dumps at 1x (`RECOMP_GL_DUMP`, race): 640×480 with Square Pixels off, 853×480 on at 16:9 (the renderer widens the columns to the picture's shape, `nv2a_post.m`); the labels follow both (`nfsu1_table`: "1x  640×480  SD", "1x  853×480  SD", "2x  1707×960  HD") | proven |
| Choice labels and help | `nfsu1_table`: "1.5x  960×720  HD", "3x  1920×1440  2K", "4x  2560×1920  2K", "8x  5120×3840  4K"; help on 2560×1440: "3x = 1920×1440 (2K QHD 1440p). This is the best step for this display …", at 2.5x "Best for this display … 3x", above it "Steps above it only smooth edges", above the cap "would need 8x … Steps above 7x can drop frames there", unknown display | proven (unit); the menu picture: `docs/screenshots/menu-scale.webp` |
| First run = the display's best step, capped | game log `[apple] display native pixels 3456x2234`, then `[options] … resolution scale 500%` with no `scale=` saved (16:9: 1944 lines, 5x); `nfsu1_table`: 1080p → 2.5x, 1440p → 3x, 1680×1050 → 2x at 16:9 and 2.5x with a saved 4:3 Picture, unknown → 2x, all capped at `GAME_SCALE_SMOOTH_MAX` = 7 | proven |
| A saved step wins | `nfsu1_options`: `scale=250` loads 2.5x whatever the first-run step; upgrade over 0.2.3 with `scale=250` saved: the 0.2.4 app logged `resolution scale 250%` | proven |
| Reset all | the row's default is recomputed each frame for the display the window is on (at the default Picture); `do_reset` sets it through `set_scale` | unit-checked; not run in the game |
| The world does not change | seeded race, master 4x against the branch's first-run 5x: identical for 4180 green steps (30 fps) and 7764 (60 fps tweak) | proven |
| Mouse pointer | full screen, mouse still: `screencapture -C` at 8 and 16 s (menu closed): no pointer; 25 and 37 s (menu open): pointer; 31 and 44 s (closed again): none. `sdl2_key_test`: hide at the first tick, show with the menu, hide on close, again after focus gain and size change | proven for full screen; the old bug was not reproduced with master at that mouse position; window and Cmd+Tab not captured |
| Window title | "NFS Underground" (`SDL_CreateWindow(GAME_TITLE …)`) | proven (code; the title bar shows in a window) |

**The cap: how it was measured.** The seeded race route (`NFSU1_SEED=1234ABCD`, menus by `RECOMP_PAD_SCRIPT`, the race by
`NFSU1_PAD_STEPS`, 200 s, full screen on the 3456×2234 panel, every other setting at its default, a throwaway HOME and a
fresh shader cache each run) at each step, under the shared game lock, each run started at 40 % CPU idle or more (the
Mac was shared with other ports' sessions all day; a fully idle Mac was not available). Frames: `RECOMP_FRAME_CSV` flips
between green step 300 and the race's last step (the step log's clock mapped to the CSV's). The default is the Xbox's
30 fps, so the test is the HP1 rule scaled to it: p99 at most 35 ms and no second under 28.5 frames (HP1: 17.5 ms and
57 at 60 fps). With the 60 fps tweak the HP1 rule itself.

| Rate | Step | Runs | p99 ms | slowest second (frames) | Result |
|---|---|---|---|---|---|
| 30 | 4x | 1 | 33.7 | 30 | holds |
| 30 | 5x | 2 | 33.7; 60.2 | 29; 15 | holds (the 60.2 run had other ports' work on the Mac; the repeat held) |
| 30 | 6x | 1 | 33.7 | 30 | holds |
| 30 | 7x | 2 | 33.5; 33.7 | 30; 30 | holds: **the cap** |
| 30 | 8x | 3 | 33.5; 68.0; 33.8 | 22; 11; 22 | drops (each run) |
| 60 | 2x | 2 | 17.2; 17.2 | 56; 18 | p99 holds; each run has one second under 57 from one single late frame (47 ms, 1010 ms), no stretch at 30 fps as at 3x and 4x: **the 60 fps cap**, the best measured step, not a clean pass of the rule; 1x not run |
| 60 | 2.5x | 1 | 20.0 | 45 | drops (4 seconds below 57) |
| 60 | 3x | 3 | 28.0; 26.2; 17.2 | 37; 33; 52 | drops (2 of 3 runs below 57 for 10-11 s) |
| 60 | 4x | 3 | 27.3; 24.5; 28.1 | 29; 28; 28 | drops (each run, 3-5 s at 30 fps) |

`GAME_SCALE_SMOOTH_MAX` = 7 (first run) and `GAME_SCALE_SMOOTH_MAX_60` = 2 (the help with the 60 fps tweak) in
`engine/CMakeLists.txt`. On the 16" MacBook Pro the first run is 5x, below the cap; the cap binds on displays that want 8x
(more than 3360 lines, 7x's own, e.g. a 6K display). The owner's 0.2.1 play test held 60 fps at 3x; this route's busiest
parts do not at 3x on the same Mac: the 60 fps help now says so. Not measured: other Macs, a window, an idle Mac.

## 10. settings.ini stores only what the player changed (0.2.4, 2026-12-21)

The kit's overlay core as in the HP1 port (main f35becf, its PORTING 3x): `settings_save` writes a row only when the player
chose it (from the file or the menu) and it differs from the row's default as the next start will see it; a row set back
to its default leaves the file, a variable set by hand is never stored, and after loading (and after Reset all) the rows
are asked for their defaults again. No row changes its default or its choices. Resolution Scale has no settings.ini key in
NFSU (the game keeps it in `nfsu1x_options.txt`, and only once the player picks a step), so its first-run step was never
frozen here; the new `nfsu1_table` check proves that two starts with nothing changed write no row (only the title line)
and never set the game's scale, and that Gamma Modern is stored and leaves the file when set back to Original.

| Item | Proof | Status |
|---|---|---|
| Untouched rows not stored | `nfsu1_table` (fails with the 0.2.4 overlay before this change: every row was written); `overlay_core_test` | proven (unit) |
| Fresh install, two starts with nothing changed | see `docs/PORTING.md`, "HP1 engine review and shared UX fixes" | see there |

