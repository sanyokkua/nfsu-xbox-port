# Settings audit: Need for Speed: Underground (Xbox)

**Version 0.2.6, 2026-12-27.** One line per row of the settings menu: what it does in the code, how that was proven, and what is missing. The
rows are in `games/nfsu/options.cpp`, in `games/common/engine_rows.inc` and in the menu's core (`overlay/`). What each row does for the
player: [player guide](player-guide.md).

The rule: a setting may only make the game better. What cannot be proven is off by default. The original stays as a choice, and choices rise
from left to right. **Status:** `proven`, `partly` (what is missing is named), `not proven`.

Measured on a MacBook Pro M1 Pro with a 3456x2234 display.

## 1. Method

- **Throwaway `HOME`** for every run, a copy of the disc, one game at a time.
- **A still race picture.** A scripted Quick Race runs until the settings menu opens while the car drives (`NFSU1_OVERLAY_SCRIPT`). The game shows
  its own pause menu and draws the same frame again and again. So a row can be changed and the frame compared.
- **One row at a time:** change it, close the menu, take the shown picture (`NFSU1_OVERLAY_SHOT`), put it back, take it again. The
  second picture is the **control**. Six controls differ from the first picture by 0.00 to 0.09 of 255. So each difference below is the row's own.
- **Numbers.** `diff` is the mean difference per colour channel, 0 to 255. The percentage after it is the share of pixels that changed by more than
  12. `edge` is the mean gradient, a measure of sharpness; the control has 4.775 at 4x.
- **Cost:** the `[gpu]` log line, each state held for 21 s. Read it as plus or minus 1 ms.
- **Input:** the controller test used the menu's injected pad (`NFSU1_OVERLAY_PAD`), the keyboard test sent key events to the game.

## 2. The rows

`game_table` (`games/nfsu/tests/game_table_checks.inc`) checks each row's default, its order and that each choice sets its variable. Default in
bold.

### Graphics

| Row (key) | Choices | Proof | Against the original; cost | Status |
|---|---|---|---|---|
| Display mode (`RECOMP_FULLSCREEN`) | Window, **Full Screen** | window 2560x1440, full screen 3456x2234, switched both ways while running | the Xbox filled the TV. F11 not tried | proven |
| Resolution Scale (`scale=`) | 1x to 8x in ten steps; **the display's best step, at most 7x** | `edge` 3.104 at 1x, 3.890 at 2x, 4.775 at 4x; race steps equal at 1x, 4x, 6x, 8x. Section 9 | sharper than the original 1x. GPU per frame 4.65 ms at 1x, 5.30 at 2x, 7.59 at 4x | proven |
| Aspect Ratio (`RECOMP_SCREEN`) | 4:3, **16:9**, Screen | pictures in a race and in the pause menu: 1.778 at 16:9, 1.547 at Screen on a 16:10 display; the race display is whole in all three. Switched in the menus: same race pictures as a start with that shape | 4:3 is the original; the others show more at the sides | proven |
| Show FPS (`RECOMP_FPS_COUNTER`) | **Off**, On | over 95 s the counter counts 3,301 frames, the frame log 3,302. Its slowest frame matches the log (34 against 34.0 ms) | off is the original | proven |
| FPS Corner (`RECOMP_FPS_CORNER`) | **Top left**, Top right, Bottom left, Bottom right | one picture per corner | no effect while Show FPS is off | proven |
| FPS Size (`RECOMP_FPS_SIZE`) | Small, **Medium**, Large | pictures of all three; a digit cell is the height divided by 240, 160 or 120 | no effect while Show FPS is off | proven |
| Anti-Aliasing (`fxaa=`) | Off, **On** | Off: `edge` 4.948 against 4.775, more jagged | smoother than the original. No GPU cost measured | proven |
| Anisotropic Filtering (`aniso=`) | Off, 2x, 4x, 8x, **16x** | on the road, Off has `edge` 4.495 against 5.005 | sharper slanted roads. No GPU cost measured | proven; 2x and 8x by log line only |
| Square Pixels (`square=`) | Off, **On** | Off: `edge` 4.617, same scene, softer across. On widens the render surface from 2560 to 3413 columns at 4x | slightly sharper. No GPU cost measured | proven |
| Car Reflections (`reflections=`) | Off, **On** | Off: the car's area `diff` 5.72, 21 %; the rest 0.02 | on is the original. No GPU gain measured | proven in a race; garage and menus not looked at |
| Detail Distance (`NFSU1_DETAIL_DISTANCE`) | Original, 2x, **4x**, 6x, 8x | Original against 4x: far cars, lamps and signs keep their finer models; 1,544 race steps identical | fewer models that change in view. No cost measured | proven; older Macs not measured |
| Gamma (`RECOMP_GAMMA`) | **Original**, Modern, Warm | Modern: 8.05 brighter. Warm: 9.63 darker and yellower | the default is the original | proven; movies not checked |
| Bloom (`RECOMP_EFFECTS`) | **Off**, On | On: 1.8 brighter around lights, `diff` 1.84, 7.3 % | off is the original. No GPU cost measured | proven |
| Sharpening (`RECOMP_SHARPENING`) | **Off**, 25% to 100% | `tests/post/run.sh`: the default changes nothing, other values match the formula to 1 of 255. In the game it changes the picture and is kept after a restart | the default is the original | proven |
| Saturation (`RECOMP_SATURATION`) | 0% to 200%, **100%** | as Sharpening | the default is the original | proven |
| Warmth (`RECOMP_WARMTH`) | -100 to +100, **0** | as Sharpening | the default is the original | proven |
| HDR (`RECOMP_HDR`) | **Off**, On | the formula, in the same test. A stored picture has no HDR range, so it cannot show the row | off is the original; experimental | not proven on an HDR screen |

### Sound

| Row (key) | Choices | Proof | Against the original | Status |
|---|---|---|---|---|
| Master Volume (`RECOMP_VOLUME`) | 0% to 100% in tens, **100%** | recorded output: 0% is silent, 50% against 100% is a factor of 1.85 to 2.00 | 100% is the game's own level | proven |
| Mute (`RECOMP_MUTE`) | **Off**, On | the recorded output is silent and the volume keeps its value; kept after a restart | off is the original | proven |

### Controls

| Row | Choices | Proof | Status |
|---|---|---|---|
| Keyboard as Controller (`RECOMP_KEYBOARD`) | Off, **Without a controller**, Always | without a controller, Return skips the opening movie; with Off it does not. `input_map_test` holds the key table | partly: Always was not run next to a real controller |
| Test controller and keys | - | the injected A button lights up in the picture and in the list. Holding B for 1 s ends the test (`overlay_core_test`) | partly: no real controller; the texts of the list were not compared with the game's own controller screen |
| Keyboard keys (**Reset to default**) | - | `input_map_test` | proven (unit test) |

### Tweaks

| Row (key) | Choices | Proof | Against the original | Status |
|---|---|---|---|---|
| Frame Rate (`NFSU1_FPS60`) | **30 (Original)**, 60 | section 3 | 60 changes the physics by 1 to 3 %. The row carries the tag "changes game" | proven as a tweak |

### Other

| Row | Proof | Status |
|---|---|---|
| Game files, Saves, Logs: Open | the row shows the real folder; the menu says that Finder opened behind the game | partly: the Finder window was not looked at |
| About | looked at in the game | proven |
| All settings: Reset to default | after changes in four rows, every row went back and the picture equals the control | proven |

## 3. Frame Rate 60

Same seed and same controller script, doubled for the run at 60:

| Row | Steps | Ticks per step (1/3600 s) | Frames in the race |
|---|---|---|---|
| 30 (Original) | 1,529 | 121: 465, 122: 598, 123: 466 | 30.0 fps, p50 33.33 ms, p99 34.2 |
| 60 | 3,214 | 61: all | 60.0 fps, p50 16.67 ms, p99 17.4 |

- The same drive at the same simulated time: in the first 5 s the speed differs by 0.03 to 0.7 %. After 10 s the car is 1.39 m away after 107 m.
- Each contact decides differently: at a wall the speeds differ by 4 to 10 % for a moment.
- So the row is off by default and marked experimental. "Better" is not claimed for it. Career and replays with 60 were not checked.
- A race never changes its step half way: the row is taken at the next race ([log](PORTING-nfsu.md#settings-that-change-while-the-game-runs)).

## 4. Order, defaults and help

- Every row starts with the original, off or the lowest choice. `row_order_problem` checks this.
- **On by default and not the original:** Resolution Scale, Aspect Ratio 16:9, Anti-Aliasing, Anisotropic Filtering, Square Pixels, Detail Distance.
  Each was shown to be sharper or to show more.
- **Bloom is off by default:** a softer, brighter picture is a matter of taste, so it cannot be proven better.
- **Not offered:** 120 fps ([why](research/step-lock-60.md)) and ambient occlusion ([why](PORTING-nfsu.md#no-ambient-occlusion)).
- `settings.ini` holds a row only when the player changed it and it differs from its default (`game_table`, `overlay_core_test`). The five rows with
  a lower-case key are the game's own. They are in `nfsu1x_options.txt`.

## 5. Repeat it

`tools/build_release.sh nfsu`, then a run in a throwaway `HOME` with
`NFSU1_OVERLAY_SCRIPT="60:open,61:close,63.6:shot"`, `NFSU1_OVERLAY_SHOT=<prefix>`, `RECOMP_FPS_LOG=1` and a pad script that stops pressing after the
menus. For Frame Rate 60 use `NFSU1_FPS60=1` with `NFSU1_STEP_LOG`, `NFSU1_SEED` and `NFSU1_PAD_STEPS`. `ctest --test-dir build/release/nfsu` runs the
table, option and input tests.

## 9. Resolution Scale: sizes, the first step and its cap

- **Size.** At 1x a race frame is 640x480 with Square Pixels off, and 853x480 with them on at 16:9. The names of the choices follow both.
- **First start.** The game takes the smallest step that fills the display's lines: 2.5x on a 1080p display, 3x at 1440p, 5x on 3456x2234. The cap is
  7x (`GAME_SCALE_SMOOTH_MAX` in `games/nfsu/game.cmake`). An unknown display gets 2x. A saved step always wins.
- **The race does not change:** identical over 4,180 steps at 30 and 7,764 at 60, at 4x against 5x.

**The cap.** The proof race of 200 s in full screen, all other rows at their defaults, an empty shader cache. A step holds when p99 is at most 35 ms and
no second has fewer than 28.5 frames; at 60 the limits are 17.5 ms and 57 frames. Other programs were running, so a single bad run counts only
when a second one is bad too.

| Frame Rate | Step | Runs | p99 ms | Slowest second, frames | Result |
|---|---|---|---|---|---|
| 30 | 4x | 1 | 33.7 | 30 | holds |
| 30 | 5x | 2 | 33.7; 60.2 | 29; 15 | holds (the first run) |
| 30 | 6x | 1 | 33.7 | 30 | holds |
| 30 | 7x | 2 | 33.5; 33.7 | 30; 30 | holds: the cap |
| 30 | 8x | 3 | 33.5; 68.0; 33.8 | 22; 11; 22 | drops |
| 60 | 2x | 2 | 17.2; 17.2 | 56; 18 | one late frame per run: the best step, not a clean pass |
| 60 | 2.5x | 1 | 20.0 | 45 | drops |
| 60 | 3x | 3 | 28.0; 26.2; 17.2 | 37; 33; 52 | drops |
| 60 | 4x | 3 | 27.3; 24.5; 28.1 | 29; 28; 28 | drops |

GPU time and memory in a race, full screen, Detail Distance 8x, with the test-only ambient occlusion on (about 5 ms of the time):

| Step | GPU time (p50) | GPU memory |
|---|---|---|
| 1x | 6.0 ms | 375 MB |
| 4x | 9.7 ms | 517 MB |
| 6x | 20.4 ms | 707 MB |
| 8x | 37.8 ms | 969 MB |

Not measured: other Macs, a window, 1x at 60.

## 10. Not proven

- Movies with Resolution Scale and Gamma; the garage and the menus with Car Reflections.
- F11; the Finder windows of the Open rows; Keyboard Always next to a controller.
- Older Macs. HDR on an HDR screen. A full Career with Frame Rate 60.
