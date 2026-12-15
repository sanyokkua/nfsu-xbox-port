# NFS Underground for Mac

*Need for Speed: Underground* (EA Black Box, 2003), the original Xbox version, running natively on Apple Silicon Macs.

## What it is

The game's own program, translated from the Xbox's x86 code into C and compiled for your Mac. It is not an emulator: there is no
virtual Xbox, the game runs as a normal Mac app, with the disc's own cars, city, music, text and movies. On top of that it has the
things that make it play well on a Mac: races at the Xbox's own speed whatever the Mac does (60 fps as an optional tweak), a 16:9 picture, up to 8x the Xbox's resolution, bloom, ambient occlusion and a
settings menu over the game.

Almost everything here is other people's work, and this is their port as much as ours:

- [nfsu1-sw](https://github.com/antoxa2584x/nfsu1-sw) by **antoxa2584x** made the game run outside the Xbox, with
  [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) by **sp00nz**, which translates Xbox games to C and stands in for the
  Xbox's hardware and system.
- [nfsu2-ios](https://github.com/myUdav4iik/nfsu2-ios) by **myUdav4iik** brought the same engine to Apple devices first, with
  a Metal renderer and an Apple host; thanks for showing it could be done. The renderer and the Mac host here are now this
  project's own code.
- [NFSU2Deadware](https://github.com/LeoDeadware/NFSU2Deadware) by **LeoDeadware** started the Mac engine work of the
  NFS Underground 2 port and had the idea of building the game on the player's own Mac. None of its code is left here (the
  renderer and effects were written again; see the changelog).

This project puts them together without changing the game's look (no HD texture packs, no translation), and shares the settings
overlay, the installer and the style with the other ports in this series
([NFS Underground 2](https://github.com/sanyokkua/nfsu2-xbox-port),
[NFS Hot Pursuit 2](https://github.com/sanyokkua/nfs-hp2-ps2-port),
[ProStreet](https://github.com/sanyokkua/speedbreaker-prostreet)).

**Version 0.2.0** (2026-12-15). The menus, Quick Race and Career work on an M1 Pro with a PS4 controller (a person played them, vibration included); races run at the Xbox's own
30 fps and speed (60 fps is a Tweak that changes the game). Nothing here was measured on another Mac.

| Area | Status |
|---|---|
| Boot, menus, movies, Quick Race | work (M1 Pro, macOS 27; a PS4 controller, scripted pads and posted keys) |
| Career (Go Underground) and its saves | works (played by a person, not to the end) |
| Speed | the Xbox's: 30 steps a second whatever the Mac does (proven by determinism runs, one drive per mode) |
| Settings menu | every row proven in the running game, a few only partly: [docs/settings-audit.md](docs/settings-audit.md) |
| Installer | the porting kit's; built from this version's sources, its tests pass; a clean install from the 0.2.0 DMG is checked before the release |
| Own code | renderer, effects, Mac host, kernel, executor and USB are this project's; the rest is credited below |

- It is an experiment, worked on when time allows; it is **not actively supported**.
- Apple Silicon and **macOS 15 or newer** only, and only the **Xbox USA disc** (the European edition has another program and
  would need its own build).
- Known issues and limits: [below](#known-issues-and-limits).

How it was made, step by step: [docs/PORTING.md](docs/PORTING.md). Changes per version: [CHANGELOG.md](CHANGELOG.md).

## Install and play

You need:
- an **Apple Silicon Mac** (M1 or newer) with **macOS 15 or newer**;
- **Apple's Command Line Tools** (the installer says how to get them if they are missing);
- about 2.5 GB of free disk space (the game's files are 1.8 GB; the translated code and its build are removed after the install);
- your own disc image (ISO) of the **USA Xbox release** of *Need for Speed: Underground*. Nothing of the game is included: the
  installer builds it on your Mac from your disc.

1. Download `NFS-Underground-<version>.dmg` from [Releases](https://github.com/sanyokkua/nfsu-xbox-port/releases/latest),
   open it and drag **NFS Underground Installer** to Applications.
2. **Open it.** The installer isn't notarized by Apple, so the first time macOS refuses. Close that message (don't move it to the
   Trash), go to **System Settings > Privacy & Security**, scroll to the message about it, click **Open Anyway** and confirm.
3. **Drop your disc image** (or a folder with the game's files) on the installer's window, or click to choose it. It shows
   what it found (game, region, whether this port can use it) before anything is written. The disc is checked by the
   executable's section digests; the European edition and other games are refused.
4. **Check where it goes.** The app goes to Applications (to `~/Applications` when that isn't writable), the game's files,
   saves and logs to `~/Library/Application Support/NFS Underground/`. You can change each place. Press Install.
5. The installer copies the game's files (1.8 GB), translates the game's program to C and compiles it, step by step, with a
   bar. It takes a few minutes, once. You can stop at any moment: it then removes what it wrote. If Apple's Command Line Tools
   are missing, it tells you to run `xcode-select --install` and press Try again.
6. **NFS Underground** opens when it is ready. You can delete the disc image and the installer afterwards. Opening the
   installer again offers Play, Rebuild (after an update; it does not ask for the disc again and keeps your saves and
   settings) or Remove (it keeps your saves and settings unless you tick the box; the shader cache always goes).

The app's icon is made from the game's own title image on your disc.

### Controls

**A controller** works as on the Xbox: anything macOS knows (Xbox, PlayStation, MFi). Connect it before or while the game runs.

**The keyboard** drives the game when no controller is connected (Settings > Controls can make it always or never):

| Key | Xbox controller | In the game |
|---|---|---|
| Arrows | D-pad and left stick | menus, steering |
| A / D | left stick left / right | steering |
| W / S | right / left trigger | gas / brake and reverse |
| Enter | A and Start | select, "press Start", pause |
| Esc, Backspace | B | back |
| Space / Left Shift | X / Y | |
| Q / E | White / Black | |
| Tab / P | Back / Start | |
| I J K L | right stick | |

Keys can be changed in the settings menu (Controls: pick a control, press Accept, then the new key; "Keyboard keys: Reset" restores the defaults). The controller's buttons are the game's own Xbox layout. A modern pad's bumpers stand in for the
original controller's White and Black buttons: **LB is White, RB is Black** (as in xemu). A press shorter than one of the
game's frames is still seen once.

### The settings menu

| | Controller | Keyboard and mouse |
|---|---|---|
| Open and close | **Back + Start** together | **F1** (on a MacBook **fn+F1**, unless the F-keys are set as standard keys) or **Cmd+,** |
| Choose a setting | D-pad or left stick up/down | arrows up/down, or the mouse |
| Change it | D-pad or left stick left/right, **A** | arrows left/right, Enter, or click the arrows |
| Change section | **LB / RB** | Q / E, Tab |
| Close | **B** | Esc |

While the menu is open the game gets no input. **In a race the game pauses:** it shows its own pause menu, which stays
when you close the settings menu; press Start (Enter) to drive on, as on the Xbox. Before the green light, in a drag race's
last seconds, in the results and in the game's menus the game keeps running behind the menu. Back or Start pressed alone reaches the game 0.12 s late (at once when you let
go sooner), so the Back + Start chord that opens the menu never reaches the game. Under the list, the chosen setting says what
it does, what you will see and what to watch out for. Every setting changes without a restart; 60 fps waits for the next race when changed during one. At
the bottom: **Exit Game** (it asks first) and **Close Menu**.

The sections, in order (the choices rise from left to right; the first one is the Xbox's own):

| Section | Setting | Choices (default in bold) | Applies |
|---|---|---|---|
| Graphics | Display mode | Window, **Full Screen** | at once (F11 also switches it, for this run) |
| | Resolution Scale | 1x, 1.5x, 2x, 2.5x, 3x, **4x**, 5x, 6x, 7x, 8x | at once |
| | Picture | 4:3 (the Xbox's), **16:9**, Screen (this display's shape, up to 16:9: no bars on a 16:10 Mac); never cut | at once |
| | Show FPS | **Off**, On: two numbers in a corner without a box, the top one the frames shown each second, the bottom one the slowest frame of that second in milliseconds | at once (also **Cmd+Option+F**) |
| | FPS Corner | **Top left**, Top right, Bottom left, Bottom right | at once |
| | FPS Size | Small, **Medium**, Large (the old size) | at once |
| | Anti-Aliasing | Off, **On** | at once |
| | Anisotropic Filtering | Off, 2x, 4x, 8x, **16x** | at once |
| | Square Pixels | Off, **On** | at once |
| | Car Reflections | Off, **On** | at once |
| | Detail Distance | Original, 2x, **4x**, 6x, 8x: detailed buildings, trees, signs and cars hold that many times as far before the game swaps to simpler models | at once |
| | Gamma | **Original**, Modern (brighter), Warm | at once |
| | Effects | **Off**, Bloom, Bloom + AO (ambient occlusion) | at once |
| Sound | Master Volume | 0% to 100% in tens, **100%** | at once |
| Controls | Keyboard as Controller | Off, **Without a controller**, Always | at once |
| | Pad and keyboard diagram, Test controller and keys, Keyboard keys: Reset to default | the test ends when you hold **B** for a second, or press Esc | |
| Tweaks | 60 fps | **Off** (races at the Xbox's 30 fps), On (60 fps; changes the game: cars handle 1 to 3 % differently, experimental) | in the menus at once; during a race from the next race |
| Other | Game files, Saves, Logs | open the folder in Finder (the window opens behind the game; the menu says "Opened in Finder") | |
| | About | version, credits, the pause note | |
| | All settings | Reset to default | |

Effects is Off by default, the Xbox's own look; Bloom adds a glow to bright lights. How each row was proven:
[docs/settings-audit.md](docs/settings-audit.md).

Resolution Scale, Anti-Aliasing, Anisotropic Filtering, Square Pixels and Car Reflections are the same settings as the game's own
**Options > Camera** (they sit there because the game's Display page has no room); changing them in either place changes both.
The game's own sliders for music and effects are in its **Options > Audio**.

### Saving and quitting

The game saves the way it always did: in its menus (profiles, Career). To quit, use **Exit Game** in the settings menu (it asks
first), **Cmd+Q**, or close the window. Progress since your last save in the game is lost, as when an Xbox is switched off.

### Your files

Everything is in `~/Library/Application Support/NFS Underground/` (each of `game/`, `saves/` and `logs/` can be somewhere
else if you changed it at install; `paths.ini` says where):

| File or folder | What |
|---|---|
| `install.json` | the installer's list of what it made and which version; Rebuild and Remove use it |
| `paths.ini` | where the game's files, saves and logs are |
| `game/` | the disc's files |
| `saves/` | the runtime's save area; the game's own saves are in `saves/xboxrecomp/UDATA` (and `TDATA`) |
| `player/` | `settings.ini` (the settings menu), `nfsu1x_options.txt` (the game's Options > Camera rows) |
| `cache/` | the shader cache |
| `logs/` | `nfsu1.log` (the last five runs before it are `nfsu1.log.1` to `.5`) and the installer's `install-<date>-<time>.log` |

Updating from 0.1.x: the installer copies saves from `game/UDATA` and `game/TDATA` to `saves/xboxrecomp/` (never over a save
that is already there) and carries your settings over.

To remove the game, use **Remove** in the installer, or delete **NFS Underground** from Applications and this folder.

### Known issues and limits

- **The settings menu does not pause the game before the green light** (a button there would skip the race intro), **nor in
  the last seconds of a drag race** (the game ignores the press there). The menu opened in the game's own menus and the
  results does not pause either. A circuit or sprint finish was not tried.
- **The 60 fps tweak changes the physics** by about 1 to 3 %: cars handle a little differently and lap times can change.
  It is off by default and experimental. The default (30 fps) is the Xbox's own.
- **Only a PS4 controller was tested** by a person (buttons, sticks, triggers and vibration work). Other pads (Xbox, MFi) and keyboard play are checked with injected pad
  and key events only: **real-pad and keyboard play are not verified by a person yet.** The controls list is not checked
  against the game's own controller screen.
- **F11** (full screen on and off) was not tried with a real key press; the same function works from the settings menu's Display mode.
- **Career was played but not to the end**; replays and split screen were not tried. A person played races (several modes)
  at 30 and at 60 fps and found the physics unchanged in feel.
- **Frame times** were measured on one M1 Pro (see "Performance" in [docs/PORTING.md](docs/PORTING.md)). A 60 Hz display, an
  external display and older Macs were not measured. Frames appear about 9 ms later than in 0.1.x (the price of an even pace).
- **4x scale and 16x filtering are on by default and are not the Xbox's look** (sharper, same scene). Original is 1x. The help
  texts "movies stay as they were" and "movies change too" (Resolution Scale, Gamma) are not checked.
- **Picture:** 16:9 (the default) shows thin bars on a 16:10 Mac; choose Screen to fill it. Screen gives 16:9 with bars on a
  display wider than 16:9 (ultrawide is not tested). The front end's 3D scenes are cropped top and bottom to the shape, as at
  16:9 before. There is no 120 fps setting (it needs NFSU1's own addresses).
- **Resolution Scale above 4x needs a fast Mac.** On the M1 Pro (race, AO on) the GPU needs 9.7 ms a frame at 4x, 20 ms
  at 6x and 38 ms at 8x, with 0.5, 0.7 and 1 GB of graphics memory. 6x still holds 30 fps; 8x does not (28 fps), and then
  the whole game runs slower (about 8 %), as the race steps are paced by frames. 5x and 7x were not measured.
- **Only the USA Xbox disc.** The installer refuses other editions.
- **One loading screen showed a flat yellow rectangle** instead of its picture in a play test of 0.2.0; it was not seen again on
  the test route or in a recording, so the cause is unknown. Light glares can look soft or smeared: that is the
  game's own halo around lights and its speed blur (also with Effects Off), not compared with a real Xbox.
- **Objects still swap to simpler models in the distance**, as on the Xbox: Detail Distance (4x by default) moves those
  swaps four times farther out, where they are much smaller, but does not remove them. Its cost was measured on one M1 Pro
  only (none seen).
- **Licences** (see [docs/PORTING.md](docs/PORTING.md), "GPL and licence blockers"):
  - the sound chip (xemu's audio, in xboxrecomp) is **LGPL-2.1-or-later**: the installer links it on your Mac so it can be
    relinked, and its text is in [LICENSES/](LICENSES/);
  - **nfsu1-sw's lifter and runtime fixes** and **nfsu2-ios's generic engine changes, as far as they remain,** have no
    license file upstream. They are used here with credit under this project's GPL-3.0-or-later, until their authors say
    otherwise or the parts are written again.

## Screenshots

| | |
|---|---|
| ![A Quick Race at night, 4x](docs/screenshots/race-4x.webp) | ![The settings menu, Display page](docs/screenshots/settings-display.webp) |
| A Quick Race at night, Resolution Scale 4x | The settings menu: Display |
| ![The settings menu, Graphics page](docs/screenshots/settings-graphics.webp) | ![The main menu](docs/screenshots/main-menu.webp) |
| The settings menu: Graphics | The main menu |

Taken on an M1 Pro, in a window.

## How it works

The Xbox runs the game's program, an x86 file called `default.xbe`, on an Intel CPU with Microsoft's kernel and an NVIDIA
graphics chip. A Mac has none of these, so:

- **The program is translated once.** A translator written in Python (xboxrecomp's) reads `default.xbe`, finds its functions
  (13,009) and writes each as a C function. Apple's compiler turns that C into ARM code for your Mac. This happens on your
  Mac, from your disc, when you install: the download holds none of the game.
- **A runtime stands in for the Xbox.** What the game asked of the Xbox's kernel (threads, files, saves, timers) is done by
  xboxrecomp's runtime with macOS. The memory layout is the Xbox's own, so the game's pointers work unchanged.
- **Graphics:** the game still talks to the Xbox's graphics chip (it writes the chip's command lists). The runtime reads those
  commands and this project's own Metal renderer draws them on your Mac's GPU, at a higher resolution. Our hooks widen the 3D view to
  16:9 (Hor+); this project's own post-effect code adds gamma, FXAA, bloom, ambient occlusion and the frame pacing.
- **Sound:** the Xbox's audio chip is emulated (code from the xemu emulator) and played through SDL.
- **Hand-written parts:** a few dozen functions are replaced or wrapped by hand (`engine/src/nfsu1_hooks.c`, this project's own code): the frame-rate limit, the widescreen view, the
  extra rows in the game's Options, and the places where a straight translation of the Xbox code doesn't work.

## Architecture

### From your disc to the app (once, when you install)

```mermaid
flowchart LR
    ISO["your disc image<br/>(Xbox, USA)"] -->|"import, section check"| GAME["the disc's files<br/>Application Support"]
    GAME -->|"default.xbe"| LIFT["xboxrecomp's translator<br/>(Python + Capstone)"]
    LIFT --> C["the game's code as C<br/>52 files"]
    C --> CLANG["clang<br/>(Command Line Tools)"]
    KIT["installer kit: the runtime, the Mac host<br/>and the settings menu, compiled; SDL"] --> CLANG
    CLANG --> APP["NFS Underground.app<br/>(icon from the disc's title image)"]
```

### While you play

```mermaid
flowchart TB
    subgraph mac["Mac host (engine/src/apple, overlay/)"]
        EV["main thread: window, keyboard,<br/>controllers (SDL)"]
        MENU["settings overlay (overlay/)"]
        PLAYER["player folder, settings.ini"]
    end
    subgraph game["the game (translated to C)"]
        CODE["the game's functions<br/>+ hand-written overrides"]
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
    CODE --> PB --> MTL["own Metal renderer<br/>+ picture effects"]
    MENU -->|"drawn over the frame"| MTL
    MTL --> SCREEN["your screen"]
```

### The repository

| Folder | What |
|---|---|
| `engine/` | everything the game is built from: the runtime (`xboxrecomp/`), the game's overrides and the Mac host (`src/`), the port's settings table (`src/overlay/nfsu1_options.cpp`) |
| `overlay/` | the porting kit's settings overlay (Dear ImGui and the Roboto font in `third_party/` and `fonts/`) |
| `installer/`, `mac/` | the installer app and the scripts it runs on the player's Mac (import and disc check, build, icon, app) |
| `tools/` | for developers: dependencies, release build, boot check, play, the installer kit and DMG, publish check |
| `tests/` | `dmg_no_game_code.sh`: the DMG holds no game code or data |
| `docs/` | how the port was made and how `engine/` was put together (`PORTING.md`), screenshots |

Everything the port is built from is in this repository; nothing is downloaded at build time but SDL's pinned source and
Capstone (pip). The repository and the DMG hold no game files and no translated code.

### Build from source (macOS, Apple Silicon)

```sh
brew install cmake ninja
python3 -m venv .venv && .venv/bin/pip install 'capstone<6'
python3 mac/copy_disc.py <your .iso> game/extracted   # your disc's files, copied out (the probe, installer/probe.py, checks the disc)
tools/build_deps.sh                   # SDL3 + sdl2-compat for macOS 15+ -> build/deps
tools/build_release.sh                # translate (engine/gen) + build -> build/release/nfsu2_recomp
tools/smoke.sh                        # boot check: 75 s, START presses, the settings menu, the last frame not black
tools/play.sh                         # play this build (its own player folder)
tools/make_dmg.sh                     # the installer DMG, checked by tests/dmg_no_game_code.sh
tools/bench.sh <binary> <stage> <label>  # frame-time table for docs/PORTING.md "Performance" (needs a quiet Mac)
installer/test.sh                     # the installer's tests (temp folders only)
```

The binary keeps the name `nfsu2_recomp`, and the environment variables their `NFSU2_` names: nfsu1-sw is a fork of nfsu2-sw
and shares its glue.

**Diagnostics.** Environment variables: `NFSU2_GAME_DIR=<folder>` (the game's files; no player folder then),
`NFSU2_FPS60=1` (the 60 fps tweak for that run), `NFSU1_STEP_LOCK=0` (test: the game's own wall-clock step, the port before the step lock), `RECOMP_FPS_LOG=1`, `RECOMP_GL_DUMP=<prefix>,<frames>` (frame dumps),
`RECOMP_FRAME_CSV=<path>` (every frame's time), `NFSU1_STEP_LOG=<file>` with `NFSU1_SEED` and `NFSU1_PAD_STEPS` (determinism logs), `NFSU2_SMOKE_SECONDS=<n>`, `NFSU1_OVERLAY_SCRIPT="<s>:open,<s>:next,..."` with `NFSU1_OVERLAY_SHOT=<prefix>` (scripted menu steps
and screenshots). The installer, headless: `NFSU1_NO_UI=1` with `NFSU1_IMPORT_ISO=<image or folder>`, `NFSU1_INSTALL_DIR=<folder>`, `NFSU1_DATA_DIR=<folder>`, `NFSU1_ACTION=install|rebuild|remove`, `NFSU1_STOP_AFTER=<step id>`. Disc check:
`python3 mac/xbe_check.py <default.xbe>`.

## Thanks

To everyone whose work this is built on:

| Project | Author | What it gives this port | License |
|---|---|---|---|
| [nfsu1-sw](https://github.com/antoxa2584x/nfsu1-sw) | antoxa2584x (Anton Artemov) | how the game is translated, and the lifter and runtime fixes (the hooks, the seed notes and the guest kernel and timing code are rewritten and ours) | no license file; used here with credit, under this project's GPL-3.0-or-later |
| [nfsu1-android](https://github.com/cherepavel/nfsu1-android) | cherepavel | ideas: the timer watchdog, R3 = next song, the flip-retire read under the interrupt locks, the KeSetTimer race fix, the 16:9 racing HUD (our hooks are our own code; the runtime fixes that reached `engine/xboxrecomp` through nfsu1-sw were rewritten from behaviour descriptions in 2026-12) | GPL-3.0-or-later (their README) |
| [nfsu2-ios](https://github.com/myUdav4iik/nfsu2-ios) | myUdav4iik | generic engine changes in `engine/xboxrecomp` (as far as they remain); the idea of the Apple host (ours is written from scratch) | no license file; as above |
| [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) | sp00nz | the Xbox translator and runtime | MIT |
| [xemu](https://github.com/xemu-project/xemu) | xemu team | the audio chip in xboxrecomp | LGPL-2.1-or-later |
| [reUndr-ps5](https://github.com/bystritskiy/reUndr-ps5) | bystritskiy | the disc check by the executable's section digests | MIT |
| [Dear ImGui](https://github.com/ocornut/imgui) | Omar Cornut | draws the settings overlay | MIT |
| [Roboto](https://fonts.google.com/specimen/Roboto) | Google | the settings overlay's font | Apache-2.0 |
| [Capstone](https://github.com/capstone-engine/capstone) | Capstone team | reads the x86 code for the translator | BSD-3-Clause |
| [SDL](https://github.com/libsdl-org/SDL), [sdl2-compat](https://github.com/libsdl-org/sdl2-compat) | SDL team | window, input, controllers, sound | Zlib |

The license texts are in [LICENSES/](LICENSES/) and in the installer (`Contents/Resources/kit/licenses/`); details in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## License

GPL-3.0-or-later as a whole ([LICENSE](LICENSE), [NOTICE](NOTICE)). The installer, the settings menu and the parts of
`engine/` written for this project (named in [NOTICE](NOTICE)) are MIT. The files of nfsu1-sw and nfsu2-ios that remain keep
their authorship and have no license file upstream (listed under Known issues and limits); how `engine/` was made from them is in
[docs/PORTING.md](docs/PORTING.md), and later changes are in this repository's history.
**If you reuse this code, keep the credit to those projects and their links**, as we do. xboxrecomp's xemu parts stay under the
LGPL-2.1 (the installer links them on your Mac, so they can be relinked with your own versions).

## Legal notice

Unofficial fan project, not affiliated with or endorsed by Electronic Arts or Microsoft. *Need for Speed* and *Underground* are
trademarks of Electronic Arts Inc.; Xbox is a trademark of Microsoft. This repository and its releases contain no game code and no
game data: you need your own legally obtained copy of the game, and the game is built from it on your own Mac.
