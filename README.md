# NFS Underground for Mac

*Need for Speed: Underground* (EA Black Box, 2003), the original Xbox version, running natively on Apple Silicon Macs.

![A night race in Olympic City, Resolution Scale 4x, Bloom and ambient occlusion (0.2.0; AO is removed in 0.2.1)](docs/screenshots/race-city.webp)

**[Download the installer](https://github.com/sanyokkua/nfsu-xbox-port/releases/latest)** ·
[Install](#install) · [Settings menu](#the-settings-menu) · [Performance](#performance) ·
[Known issues](#known-issues-and-limits) · [How it works](#how-it-works) · [Build from source](#build-from-source) ·
[Changelog](CHANGELOG.md)

**Version 0.2.5.** Experimental, worked on when time allows; **not actively supported**.

## Contents

- [The game](#the-game)
- [This port](#this-port)
- [Screenshots](#screenshots)
- [What you need](#what-you-need)
- [Install](#install)
- [Play](#play): [controls](#controls), [the settings menu](#the-settings-menu), [saving and quitting](#saving-and-quitting)
- [Performance](#performance)
- [Your files](#your-files)
- [Known issues and limits](#known-issues-and-limits)
- [How it works](#how-it-works) and [architecture](#architecture)
- [Build from source](#build-from-source)
- [Documentation](#documentation)
- [Thanks](#thanks), [license](#license), [legal notice](#legal-notice)

## The game

*Need for Speed: Underground* takes the series to the night-time street-racing scene of the early 2000s: Olympic City,
tuned imports, neon and a hip-hop and rock soundtrack. You race circuits and sprints, drift for points, and win drag races
with well-timed gear shifts. The Career ("Go Underground") earns you money, style points and parts to build your car up
visually and under the hood. Quick Race lets you play any mode at once.

## This port

The game's own program, translated from the Xbox's x86 code into C and compiled for your Mac. **It is not an emulator:**
there is no virtual Xbox. The game runs as a normal Mac app, with the disc's own cars, city, music, text and movies. You
bring your own disc image; the installer builds the game on your Mac.

On top of the original it adds what makes it play well on a Mac:

- **The Xbox's own speed and physics**: races run at the Xbox's 30 steps a second whatever your Mac does, so the race is the
  same as on the console. 60 fps is an optional tweak (it changes the physics by 1 to 3 %).
- **A sharper, wider picture**: 4:3, 16:9 or your screen's own shape (nothing is ever cut off), up to 8x the Xbox's
  resolution, anti-aliasing, 16x texture filtering, and a Detail Distance setting that keeps detailed models farther away.
- **Optional effects**: bloom, and a choice of gamma.
- **A settings menu over the game**, opened with Back + Start or F1. Every setting changes at once, with help on each.
- **Controllers and keyboard**: any controller macOS knows, with vibration; the keyboard, with keys you can change.
- **An installer app** that checks your disc, builds the game and can rebuild or remove it later, keeping your saves.

Status, on an M1 Pro with macOS 27 and a PS4 controller (a person played these):

| Area | Status |
|---|---|
| Boot, menus, movies | work |
| Quick Race: circuit, sprint, drift, drag | work, at 30 and at 60 fps |
| Career (Go Underground), saves | work (played, not to the end) |
| Controller | PS4 controller: buttons, sticks, triggers, vibration. Others and the keyboard: checked with injected input only |
| Settings menu | every row proven in the running game: [docs/settings-audit.md](docs/settings-audit.md) |
| Installer | install, Stop, Rebuild, Remove, a wrong disc, a running game, a copied install and the update from 0.2.4 checked from the 0.2.5 DMG |

Only the **USA Xbox disc** works (the European edition has another program). Only Apple Silicon Macs.

## Screenshots

| | |
|---|---|
| ![Circuit race in a tunnel](docs/screenshots/race-tunnel.webp) | ![Drift event with a 4x combo](docs/screenshots/drift.webp) |
| A circuit race, through a tunnel | Drift: chaining combos for points |
| ![Drag race at the start line](docs/screenshots/drag-start.webp) | ![Drag race at 154 mph](docs/screenshots/drag-speed.webp) |
| Drag: the start, with a "Short shift!" | Drag: 154 mph under the highway |
| ![Choosing a car](docs/screenshots/car-select.webp) | ![The garage](docs/screenshots/garage.webp) |
| Quick Race: choosing a car | The garage, with the game's soundtrack |

Taken from a recording on an M1 Pro (full screen, 16:10 display, Picture "Screen", 4x, Bloom + AO (0.2.0; removed in 0.2.1), Show FPS on in the
bottom-right corner).

## What you need

| | |
|---|---|
| Mac | Apple Silicon (M1 or newer). Intel Macs are not supported |
| macOS | 15 (Sequoia) or newer |
| Apple's Command Line Tools | needed to build the game on your Mac; the installer checks and tells you how to get them (`xcode-select --install`, about 1 GB). Xcode itself is not needed |
| Disk space | about 2.5 GB (the game's files are 1.8 GB) |
| Memory | 8 GB is enough: at the default settings the game uses about 0.5 GB, plus about 0.45 GB of graphics memory at 4x (Apple Silicon shares one memory). Resolution Scale 8x needs about 1 GB of graphics memory ([Performance](#performance)) |
| The game | your own disc image (ISO) or a folder with the files of the **USA Xbox release** of *Need for Speed: Underground*. Nothing of the game is included |

## Install

1. **Download** `NFS-Underground-0.2.5.dmg` from [Releases](https://github.com/sanyokkua/nfsu-xbox-port/releases/latest),
   open it. **NFS Underground Installer** runs right from the disk image: copying it to Applications is not
   needed. It is not a launcher: once the game is installed you can delete it; open it from the DMG again to update or
   remove the game.
2. **Open it.** The installer isn't notarized by Apple, so the first time macOS refuses. Close that message (don't move it to
   the Trash), go to **System Settings > Privacy & Security**, scroll to the message about it, click **Open Anyway** and
   confirm.
3. **Drop your disc image** (`.iso`, `.xiso`, `.bin`/`.cue`) or a folder with the game's files on the window, or click
   Choose. The installer reads it and shows what it found before anything is written: game, region, and whether this port
   can use it. Other editions and other games are refused.
4. **Check where it goes.** The app goes to Applications; the game's files, saves and logs go to
   `~/Library/Application Support/NFS Underground/`. You can change each place. Press **Install**.
5. **Wait a few minutes.** The installer copies the game's files, translates the game's program to C, compiles it and builds
   the app, with a bar and the time of each step (about 2 minutes 15 seconds on an M1 Pro). "Show details" shows what it is
   doing. You can stop at any time until the last step (Finish, a few seconds): it removes what it wrote. If the game is
   running, the installer asks you to quit it first.
6. **Play.** NFS Underground opens when it is ready (you can untick that). You can delete the disc image and the installer
   afterwards. Opening the installer again offers **Play**, **Rebuild** (after an update; it does not need the disc again and
   keeps your saves and settings) and **Remove** (it keeps your saves unless you tick the box).

| | |
|---|---|
| ![Choose your disc](docs/screenshots/installer-choose.webp) | ![What we found](docs/screenshots/installer-found.webp) |
| 1. Drop or choose your disc image | 2. What it found, before anything is written |
| ![Where it goes](docs/screenshots/installer-where.webp) | ![Installing](docs/screenshots/installer-progress.webp) |
| 3. Where each part goes | 4. Installing, with the details open |

The app's icon is made from the game's own title image on your disc. Updating from 0.1.x: open the new installer and
choose Rebuild; your saves and settings are carried over.

## Play

### Controls

**A controller** works as on the Xbox: anything macOS knows (Xbox, PlayStation, MFi). Connect it before or while the game
runs. A modern pad's bumpers stand in for the original controller's White and Black buttons: **LB is White, RB is Black**.

| Controller (PS4 name) | In the game |
|---|---|
| Right trigger (R2) | throttle |
| Left trigger (L2) | brake, reverse |
| Left stick, D-pad | steer; menus |
| A (Cross) | e-brake; select in menus |
| B (Circle) | nitrous; back in menus |
| X (Square) / Y (Triangle) | shift up / shift down; help in menus |
| Black (R1) / White (L1) | look back / change camera |
| Start (Options) | pause |
| Back (Share) | reset car |

**The keyboard** drives the game when no controller is connected (Settings > Controls can make it always or never):

| Key | Xbox controller | In the game |
|---|---|---|
| W / S | right / left trigger | throttle / brake and reverse |
| A / D, arrows | left stick, D-pad | steering, menus |
| Enter, Keypad Enter | A | e-brake; select |
| Esc, Backspace | B | nitrous; back |
| Space / Left Shift | X / Y | shift up / shift down |
| E / Q | Black / White | look back / change camera |
| P | Start | pause |
| Tab | Back | reset car |
| I J K L | right stick | |

Keys can be changed in the settings menu (Controls: choose a control, press Accept, then the new key).

### The settings menu

| | Controller | Keyboard and mouse |
|---|---|---|
| Open and close | **Back + Start** together (Share + Options on a PS4 pad) | **F1** (on a MacBook **fn+F1**) or **Cmd+,** |
| Choose a section or a setting | D-pad or left stick up/down | arrows up/down, or the mouse |
| Go into a section | **A** or right | Enter or right, or click it |
| Change a setting | D-pad or left stick left/right, **A** | arrows left/right, Enter, or click the arrows |
| Back one level (settings, sections, close) | **B** | Esc |
| Jump to the sections / to Exit Game and Close Menu | **LB** / **RB** | Q (Shift+Tab, Page Up) / E (Tab, Page Down) |

The menu has three parts, and a frame shows which one you are in: the sections on the left, the section's settings, and
the Exit Game / Close Menu buttons. It opens on the section it was on. The mouse pointer shows only while the menu is
open, and reaches every part; over the game's picture it is hidden at once, also with a still mouse, after full screen and
after Cmd+Tab back (in a window it stays visible over the title and menu bar). settings.ini keeps only the settings you
changed; the others follow their defaults.

| | |
|---|---|
| ![Graphics: display](docs/screenshots/menu-graphics.webp) | ![Graphics: quality and look](docs/screenshots/menu-quality.webp) |
| Graphics: display and the FPS counter | Graphics: quality, detail, gamma and effects |
| ![Controls](docs/screenshots/menu-controls.webp) | ![Tweaks](docs/screenshots/menu-tweaks.webp) |
| Controls: the pad diagram, keys and the live test | Tweaks: 60 fps, marked "changes game" |

- **In a race the game pauses** behind the menu, on its own pause menu; choose Resume Race (**A**, Enter) to drive on, as on the Xbox.
  Before the green light, in a drag race's last seconds, in the results and in the game's own menus the game keeps running
  behind the menu.
- Under the list, the chosen setting says **what it does, what you will see and what to watch out for**.
- **Every setting changes at once**, without a restart. 60 fps changed during a race starts with the next race, so a race
  never changes its physics halfway.
- The choices go from the Xbox's own (or Off) on the left to more on the right. At the bottom: **Exit Game** (it asks
  first) and **Close Menu**.

| Section | Setting | Choices (default in bold) |
|---|---|---|
| Graphics | Display mode | Window, **Full Screen** (F11 also switches it) |
| | Resolution Scale | 1x, 1.5x, 2x, 2.5x, 3x, 4x, 5x, 6x, 7x, 8x, each with its size and tier ("3x  1920×1440  2K"). **First run: the best step for your display, at most 7x** (see below) |
| | Picture | 4:3 (the Xbox's), **16:9**, Screen (your display's shape, up to 16:9: no bars on a 16:10 Mac). Never cut |
| | Show FPS | **Off**, On (also **Cmd+Option+F**): frames shown each second on top, the slowest frame of that second in milliseconds below |
| | FPS Corner, FPS Size | **Top left**, top right, bottom left, bottom right; Small, **Medium**, Large |
| | Anti-Aliasing | Off, **On** |
| | Anisotropic Filtering | Off, 2x, 4x, 8x, **16x** |
| | Square Pixels | Off, **On** |
| | Car Reflections | Off, **On** |
| | Detail Distance | Original, 2x, **4x**, 6x, 8x: how far detailed buildings, trees, signs and cars stay before the game swaps to simpler models |
| | Gamma | **Original**, Modern (brighter), Warm |
| | Effects | **Off**, Bloom |
| Sound | Master Volume | 0% to 100%, **100%** (the game's own music and effects sliders are in its Options > Audio) |
| Controls | Keyboard as Controller | Off, **Without a controller**, Always |
| | Pad diagram, key list, Test controller and keys, Reset keys | the test ends when you hold **B** for a second, or press Esc |
| Tweaks | 60 fps | **Off** (the Xbox's 30 fps), On (experimental: cars handle 1 to 3 % differently) |
| Other | Game files, Saves, Logs | open the folder in Finder (behind the game; the menu says so) |
| | About, Reset all settings | |

**Resolution Scale on the first run.** With no scale saved, the game starts at the smallest step that fills your
display's lines (the Xbox draws 480: a 1080p display gets 2.5x, a 1440p one 3x, the 16" MacBook Pro 5x), but never above
7x, the highest step that kept every race second at 30 fps on an M1 Pro (docs/settings-audit.md). The help under the
row says which step is best for the display and, above the cap, that the display would need more. A step you choose is
saved and wins from then on; Reset all goes back to the display's step. 2x when the display is unknown.

![Resolution Scale in the settings menu](docs/screenshots/menu-scale.webp)

Resolution Scale, Anti-Aliasing, Anisotropic Filtering, Square Pixels and Car Reflections are also in the game's own
**Options > Camera**; changing them in either place changes both. How each row was proven:
[docs/settings-audit.md](docs/settings-audit.md).

### Saving and quitting

The game saves the way it always did: in its menus (profiles, Career). To quit, use **Exit Game** in the settings menu,
**Cmd+Q**, or close the window. Progress since your last save is lost, as when an Xbox is switched off.

## Performance

Measured on a MacBook Pro M1 Pro (32 GB), macOS 27, 3456x2234 display, in races:

| Setting | Frames | GPU time per frame | Graphics memory |
|---|---|---|---|
| 4x (the default until 0.2.3), 16:9, Effects Off | 30 fps, 33.3 ms each (p99 33.6 ms) | 10 to 13 ms | 0.45 to 0.5 GB |
| 4x with Bloom + AO (0.2.0), 60 fps tweak | 60 fps, no missed frames | 9 to 11 ms | about 0.5 GB |
| 1x (the Xbox's resolution) | 30 fps | 6 ms | 0.4 GB |
| 6x | 30 fps | 20 ms | 0.7 GB |
| 8x | 28 fps: **the game runs about 8 % slower** | 38 ms | 1 GB |

- The races are paced by frames, as on the Xbox. A Mac that can't draw a frame in time makes the whole game slower, not just
  the picture: choose a lower Resolution Scale if the FPS counter shows less than 30 (or 60 with the tweak).
- **Play test on that Mac (2026-12-17, 0.2.1, 60 fps tweak):** 3x held 60 fps all the time. 4x held 60 too, but with a lot
  of lights or particles (smoke, sparks) it dipped to about 50 fps, and the game slowed a little with it. At 30 fps, 6x
  holds (measured above); the player expects 8x to feel fine at 30 fps too, though the bench shows it about 8 % slow.
  **Advice:** with 60 fps choose 3x, or 4x if short dips are fine; at 30 fps up to 7x.
- **The first-run cap (2026-12-21, 0.2.4):** the same seeded race at each step, 30 fps: 4x to 7x kept time (p99 33.5 to
  33.7 ms, no second under 29 frames; one of two 5x runs dropped frames while other work ran on the Mac, the repeat held;
  both 7x runs held); 8x dropped frames in each of three runs (a second at 11 to 22 frames). So a first run picks at most 7x (this Mac's 16:10 panel gets 5x). With the 60 fps tweak, in that race: 2x
  kept p99 at 17.2 ms with one late frame per run (so not a clean pass); 2.5x dropped to 45 fps in its slowest second,
  3x and 4x to about 30 fps for some seconds in the busiest parts (the menu's help says "2x" for 60 fps;
  the play test above found 3x fine).
- Each scale gives exactly the same race (checked step by step).
- Install: 2 minutes 14 seconds. The game itself (the process) peaks at about 0.47 GB of memory.
- Older Macs (M1, M2 without Pro), external displays and 60 Hz-only displays were not measured.

More numbers: [docs/PORTING.md](docs/PORTING.md), "Performance".

## Your files

Everything is in `~/Library/Application Support/NFS Underground/` (`game/`, `saves/` and `logs/` can be elsewhere if you
changed them at install; `paths.ini` says where):

| File or folder | What |
|---|---|
| `install.json` | the installer's record of what it made; Rebuild and Remove use it |
| `paths.ini` | where the game's files, saves and logs are |
| `game/` | the disc's files |
| `saves/` | the game's saves (`saves/xboxrecomp/UDATA`, `TDATA`) |
| `player/` | `settings.ini` (the settings menu), `nfsu1x_options.txt` (the game's Options > Camera rows) |
| `cache/` | the shader cache |
| `logs/` | `nfsu1.log` (and the five runs before it) and the installer's logs |

To remove the game, use **Remove** in the installer, or delete **NFS Underground** from Applications and this folder.

## Known issues and limits

- **The settings menu pauses only a race in progress**: not before the green light, not in a drag race's last seconds, not
  in the results or the game's menus. The game itself does take Start in the race intro and the countdown (its pause menu
  holds the race); the menu does not send it there yet, because the port cannot yet tell that pause from a running intro
  and a press could close a pause you opened yourself (docs/PORTING.md, "Backport from NFS Underground 2").
- **The 60 fps tweak changes the physics** by about 1 to 3 %: cars handle a little differently and lap times can change.
  It is off by default. The default (30 fps) is the Xbox's own. There is no 120 fps.
- **Only a PS4 controller was tested by a person.** Other pads and keyboard play were checked with injected input only.
- **Career was played but not to the end**; replays and split screen were not tried.
- **Performance was measured on one M1 Pro.** Resolution Scale above 4x needs a fast Mac (see [Performance](#performance)).
- **The first run picks the display's Resolution Scale (5x on a 16" MacBook Pro) and 16x filtering**; they look
  sharper than the Xbox; 1x and Off are the original. The first-run step was measured on one M1 Pro only.
- **Resolution Scale's "best step" with Picture "Screen" on a second display** follows the display the window is on,
  while the picture's shape follows the main display; the advice can then be one step high. A window launched on
  another display may also hide the pointer there until the mouse moves.
- **Objects still swap to simpler models in the distance**, as on the Xbox; Detail Distance moves the swaps farther out.
  Light glares look soft: that is the game's own halo and speed blur.
- **The sound changes of 0.2.2** (output limiter, resampler, volume ramps) were measured, not yet listened to by a
  person: the race is about 1 dB louder on average and its peaks 3 to 6 dB higher.
- **One loading screen showed a flat yellow rectangle** once in a play test; it was not seen again.
- **Picture:** displays wider than 16:9 get bars (not tested on an ultrawide display).
- **Only the USA Xbox disc.**
- **Licences:** see [License](#license). Parts of the runtime from nfsu1-sw and nfsu2-ios have no license upstream.

## How it works

The Xbox runs the game's program, an x86 file called `default.xbe`, on an Intel CPU with Microsoft's kernel and an NVIDIA
graphics chip. A Mac has none of these, so:

- **The program is translated once, on your Mac.** xboxrecomp's translator reads `default.xbe`, finds its 12,945 functions
  and writes each as C. Apple's compiler turns that C into ARM code. The download holds none of the game.
- **A runtime stands in for the Xbox.** What the game asks of the Xbox's kernel (threads, files, saves, timers) is done with
  macOS. The memory layout is the Xbox's own, so the game's pointers work unchanged.
- **Graphics:** the game still writes the Xbox graphics chip's command lists. The runtime reads them and this project's
  Metal renderer draws them on your Mac's GPU at a higher resolution, with the picture effects on top.
- **The game clock:** each race step gets exactly the Xbox's frame time, and steps are paced to a 60 Hz clock like the
  console's, so a race is the same on every Mac and at every setting.
- **Sound:** the Xbox's audio chip is emulated (xemu's code) and played through SDL.
- **Hand-written parts:** a few dozen functions are wrapped by hand (`games/nfsu/hooks.c`): the widescreen view and
  race display, the extra rows in the game's Options, the detail distance, the step lock, and places where a straight
  translation doesn't work.

### Architecture

From your disc to the app (once, when you install):

```mermaid
flowchart LR
    ISO["your disc image<br/>(Xbox, USA)"] -->|"read-only check"| GAME["the disc's files<br/>Application Support"]
    GAME -->|"default.xbe"| LIFT["xboxrecomp's translator<br/>(Python + Capstone)"]
    LIFT --> C["the game's code as C<br/>52 files"]
    C --> CLANG["clang<br/>(Command Line Tools)"]
    KIT["installer kit: the runtime, the Mac host<br/>and the settings menu, compiled; SDL"] --> CLANG
    CLANG --> APP["NFS Underground.app<br/>(icon from the disc's title image)"]
```

While you play:

```mermaid
flowchart TB
    subgraph mac["Mac host (engine/src/apple, overlay/)"]
        EV["main thread: window, keyboard,<br/>controllers (SDL)"]
        MENU["settings menu (overlay/)"]
        PLAYER["player folder, settings.ini"]
    end
    subgraph game["the game (translated to C)"]
        CODE["the game's functions<br/>+ hand-written hooks"]
    end
    subgraph runtime["Xbox runtime (xboxrecomp)"]
        KRN["kernel: threads, files, saves, timers"]
        PAD["controller (USB pad)"]
        APU["audio chip (from xemu)"]
        PB["graphics command lists"]
    end
    EV --> PAD --> CODE
    EV -->|"Back+Start, F1"| MENU
    CODE --> KRN
    CODE --> APU --> OUT["SDL sound"]
    CODE --> PB --> MTL["Metal renderer<br/>+ picture effects"]
    MENU -->|"drawn over the frame"| MTL
    MTL --> SCREEN["your screen"]
```

| Folder | What |
|---|---|
| `engine/` | the runtime (`xboxrecomp/`) and the Mac host (`src/`) |
| `games/nfsu/` | the game's own code: hooks, step lock, settings table (`options.cpp`), pads, tests |
| `overlay/` | the porting kit's settings menu (Dear ImGui and the Roboto font) |
| `installer/`, `mac/` | the installer app, its disc probe and the scripts it runs on your Mac (copy, build, icon, app) |
| `tools/` | for developers: dependencies, release build, boot check, the DMG, the publish check |
| `tests/` | `dmg_no_game_code.sh`: the DMG holds no game code or data |
| `docs/` | how the port was made ([PORTING.md](docs/PORTING.md)), the settings proof ([settings-audit.md](docs/settings-audit.md)), screenshots |

## Build from source

On an Apple Silicon Mac with macOS 15+, Apple's Command Line Tools, [Homebrew](https://brew.sh) and your own disc image:

```sh
brew install cmake ninja
python3 -m venv .venv && .venv/bin/pip install 'capstone<6'
python3 mac/copy_disc.py <your .iso> game/nfsu        # the disc's files
tools/build_deps.sh                    # SDL3 + sdl2-compat -> build/deps
GAME_XBE=game/nfsu/default.xbe tools/build_release.sh nfsu   # translate and build -> build/release/nfsu/nfsu_recomp
tools/smoke.sh nfsu                    # boot check: 75 s, START presses, the settings menu, the last frame not black
tools/play.sh nfsu                     # play this build (its own player folder)
tools/make_dmg.sh <your .iso>          # the installer DMG, checked by tests/dmg_no_game_code.sh
installer/test.sh                      # the installer's tests (temp folders only)
```

The engine's environment variables start with `RECOMP_`, the game's own with `NFSU1_`. Diagnostics: `RECOMP_FPS_LOG=1` (frame and GPU times), `RECOMP_FRAME_CSV=<file>`, `RECOMP_GL_DUMP=<prefix>,<frames>`,
`NFSU1_STEP_LOG=<file>` with `NFSU1_SEED` and `NFSU1_PAD_STEPS` (race determinism logs), `NFSU1_OVERLAY_SCRIPT` with
`NFSU1_OVERLAY_SHOT` (scripted menu steps and shots). The installer without a window: `NFSU1_NO_UI=1` with
`NFSU1_IMPORT_ISO=<image>` and `NFSU1_INSTALL_DIR=<folder>`. Full list: [docs/PORTING.md](docs/PORTING.md).

## Documentation

| Document | What |
|---|---|
| [CHANGELOG.md](CHANGELOG.md) | changes per version |
| [docs/PORTING.md](docs/PORTING.md) | how the port was made: each problem, its cause, the fix and the evidence; performance; licence blockers |
| [docs/settings-audit.md](docs/settings-audit.md) | how each setting was proven in the running game |
| [AGENTS.md](AGENTS.md) | for developers and coding agents working on this repository |
| [porting kit](https://github.com/sanyokkua/porting-kit) | the method, the installer and settings-menu templates, and the lessons from this and the other ports |

## Thanks

To everyone whose work this is built on:

| Project | Author | What it gives this port | License |
|---|---|---|---|
| [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) | sp00nz | the Xbox translator and runtime | MIT |
| [nfsu1-sw](https://github.com/antoxa2584x/nfsu1-sw) | antoxa2584x (Anton Artemov) | made NFSU run outside the Xbox: how the game is translated, and the lifter and runtime fixes that remain (the hooks, seeds, kernel and timing are rewritten and ours) | no license file; used with credit under this project's GPL-3.0-or-later |
| [nfsu2-ios](https://github.com/myUdav4iik/nfsu2-ios) | myUdav4iik | brought this engine to Apple devices first; generic engine changes in `engine/xboxrecomp` as far as they remain (the renderer and Mac host here are written from scratch) | no license file; as above |
| [nfsu1-android](https://github.com/cherepavel/nfsu1-android) | cherepavel | ideas: the timer watchdog, the 16:9 racing HUD and runtime fixes (our code is written from descriptions) | GPL-3.0-or-later |
| [NFSU2Deadware](https://github.com/LeoDeadware/NFSU2Deadware) | LeoDeadware | the idea of building the game on the player's Mac (no code left) | MIT |
| [xemu](https://github.com/xemu-project/xemu) | xemu team | the audio chip in xboxrecomp | LGPL-2.1-or-later |
| [reUndr-ps5](https://github.com/bystritskiy/reUndr-ps5) | bystritskiy | the disc check by the executable's section digests | MIT |
| [Dear ImGui](https://github.com/ocornut/imgui) | Omar Cornut | draws the settings menu | MIT |
| [Roboto](https://fonts.google.com/specimen/Roboto) | Google | the settings menu's font | Apache-2.0 |
| [Capstone](https://github.com/capstone-engine/capstone) | Capstone team | reads the x86 code for the translator | BSD-3-Clause |
| [SDL](https://github.com/libsdl-org/SDL), [sdl2-compat](https://github.com/libsdl-org/sdl2-compat) | SDL team | window, input, controllers, sound | Zlib |

Other ports in this series: [NFS Underground 2](https://github.com/sanyokkua/nfsu2-xbox-port),
[NFS Hot Pursuit 2](https://github.com/sanyokkua/nfs-hp2-ps2-port),
[ProStreet](https://github.com/sanyokkua/speedbreaker-prostreet).

## License

GPL-3.0-or-later as a whole ([LICENSE](LICENSE), [NOTICE](NOTICE)). The installer, the settings menu and the parts of
`engine/` written for this project (named in [NOTICE](NOTICE)) are MIT. The files of nfsu1-sw and nfsu2-ios that remain keep
their authorship and have no license file upstream; [docs/PORTING.md](docs/PORTING.md) ("GPL and licence blockers") lists
them. **If you reuse this code, keep the credit to those projects and their links.** xboxrecomp's xemu parts stay under the
LGPL-2.1: the installer links them on your Mac, so they can be relinked with your own versions. The license texts are in
[LICENSES/](LICENSES/) and in the installer; details in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Legal notice

Unofficial fan project, not affiliated with or endorsed by Electronic Arts or Microsoft. *Need for Speed* and *Underground*
are trademarks of Electronic Arts Inc.; Xbox is a trademark of Microsoft. This repository and its releases contain no game
code and no game data: you need your own legally obtained copy of the game, and the game is built from it on your own Mac.
