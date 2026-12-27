<p align="center"><img src="docs/screenshots/nfsu/logo.webp" alt="Need for Speed: Underground title screen" width="640"></p>

# Need for Speed: Underground for Mac

*Need for Speed: Underground* (Xbox) as a native app for Apple Silicon Macs. Version 0.2.6.

**[Download](https://github.com/sanyokkua/nfsu-xbox-port/releases/latest)** · [Install](#install) · [Controls and settings](#controls-and-settings) · [Player guide](docs/player-guide.md) · [Problems?](docs/troubleshooting.md)

More games ported to the Mac are on this site: **[Mac Game Ports](https://sanyokkua.github.io/porting-kit/)**

> [!IMPORTANT]
> This is an unofficial fan project, made in free time. No game files are included: you need your own copy of the game.

| | |
|---|---|
| Game | Need for Speed: Underground |
| Developer, publisher | EA Black Box, Electronic Arts |
| Year, genre | 2003, street racing |
| Ported from | Xbox, USA disc |
| Runs on | Macs with Apple Silicon (M1 or newer), macOS 15 or newer |
| Status | **Playable**, version 0.2.6 |

## About

You race through a city at night: in a Career, where you win money, style points and parts for your car, or in single Quick Races such as circuit, sprint, drag and drift.

This port turns the original Xbox program into a Mac program. It is not an emulator. An installer on your Mac builds the game from your own disc image. The city, cars, music and movies come from your disc. By default the races run at the Xbox's own speed, with its physics.

What is added:

- a sharper picture, up to 8 times the original resolution;
- a wide picture: 16:9 or the shape of your screen. In races it shows more of the street at the sides, with nothing cut off;
- a settings menu over the game, with detail distance, reflections, bloom (a glow around lights), brightness and an optional 60 fps;
- Xbox, PlayStation and many other controllers, or the keyboard.

The project is worked on when there is free time, so answers and fixes can take a while.

## Screenshots

| | |
|---|---|
| ![The main menu with Quick Race selected and a tuned car behind it](docs/screenshots/nfsu/01-menu-main.webp) | ![A yellow Golf at the start line between the crowd and a blue rival](docs/screenshots/nfsu/02-gameplay-start-line.webp) |
| Main menu | The start of a circuit race |
| ![Night race in the city, big arrow signs at the corner and the rivals ahead](docs/screenshots/nfsu/03-gameplay-city-race.webp) | ![Racing along a park wall, sparks fly from the fence](docs/screenshots/nfsu/04-gameplay-park-road.webp) |
| In the city | Along the park |
| ![The settings menu open over the game, on the Graphics page](docs/screenshots/nfsu/05-settings-graphics.webp) | |
| Settings menu | |

**The macOS security warning.** It comes once, when you open the installer ([what to do](docs/troubleshooting.md#macos-blocks-the-installer)). The picture is an example: your installer has another name.

<img src="docs/screenshots/macos/2-open-anyway.webp" width="260" alt="macOS asks whether to open the installer, with the buttons Open Anyway and Done">

**Resolution Scale**, the same moment:

| 1x (original) | 2x | 4x |
|---|---|---|
| ![A race through a park road at 1x, with jagged edges](docs/screenshots/nfsu/compare-scale-1x.webp) | ![The same moment at 2x](docs/screenshots/nfsu/compare-scale-2x.webp) | ![The same moment at 4x, with smooth edges](docs/screenshots/nfsu/compare-scale-4x.webp) |

**Aspect Ratio**, the same moment. The wide picture shows more of the street at the sides:

| 4:3 (original) | 16:9 |
|---|---|
| ![The start of a race in 4:3, two rivals in view](docs/screenshots/nfsu/compare-picture-4x3.webp) | ![The same moment in 16:9, three rivals in view](docs/screenshots/nfsu/compare-picture-16x9.webp) |

## Install

**You need:**

- a Mac with Apple Silicon and macOS 15 or newer;
- your own disc image (ISO) of the **USA** Xbox version, or a folder copied from that disc. Other versions do not work;
- 2.5 GB of free disk space;
- Apple's free Command Line Tools. The installer tells you if they are missing and how to get them.

**Steps:**

1. Download [`NFS-Underground.dmg`](https://github.com/sanyokkua/nfsu-xbox-port/releases/latest/download/NFS-Underground.dmg), always the newest version, and open it. What is new and the checksum: [Releases](https://github.com/sanyokkua/nfsu-xbox-port/releases/latest).
2. Open the installer in the window that appears. macOS blocks it the first time, because the app is not checked by Apple. Close the message, open **System Settings > Privacy & Security**, scroll down and click **Open Anyway** ([steps with pictures](docs/troubleshooting.md#macos-blocks-the-installer)).
3. Drop your disc image on the window. The installer shows which game it found. Click **Continue**.
4. Check the folders, click **Install** and wait. It takes about 5 minutes on an M1 Pro; a busy Mac takes longer.
5. Play. **NFS Underground** is in your Applications folder.

To update, download the new installer, open it and choose **Rebuild**. To remove the game, open the installer and choose **Remove**. Your saves are kept unless you choose to delete them. More: [Player guide](docs/player-guide.md#update-and-remove).

## Controls and settings

| Action | Controller (Xbox / PlayStation) | Keyboard |
|---|---|---|
| Throttle | Right trigger (R2) | W |
| Brake, reverse | Left trigger (L2) | S |
| Steer | Left stick or D-pad | A, D or left and right arrows |
| Handbrake; select | A (Cross) | Return |
| Nitrous; back | B (Circle) | Esc |
| Shift up, down | X, Y (Square, Triangle) | Space, Left Shift |
| Look back; camera | RB, LB (R1, L1) | E, Q |
| Pause | Start (Options) | P |
| **Open the settings menu** | **Back + Start** (Share + Options) | **F1** or **Cmd+,** |

On a MacBook, press **fn+F1**.

The settings menu opens over the game, and most changes work at once. Each setting has a short explanation.

| Section | What you can change |
|---|---|
| Graphics | full screen, resolution, picture shape, FPS counter, edges and road sharpness, reflections, detail distance, brightness, colors, HDR, bloom |
| Sound | master volume, mute |
| Controls | keyboard use and keys, controller test |
| Tweaks | frame rate |
| Other | open the folders with game files, saves and logs; reset all settings |

All settings, saves and folders are described in the [Player guide](docs/player-guide.md).

## Known issues

- A high Resolution Scale can make the whole game run slower. Choose a lower one.
- The optional 60 fps changes how the cars handle, mostly by 1 to 3 %. Leave it off for the Xbox's own behaviour.
- The settings menu does not pause the game before the green light. Open it a little later, or pause first.
- In the wide picture the menus and the race displays (speed, laps, positions) are drawn wider than in 4:3. The street and the cars keep their shape.
- Buildings and cars change shape far away, as on the Xbox. **Detail Distance** moves this farther out.

Full list and solutions: [Troubleshooting](docs/troubleshooting.md).

## Build the installer yourself

You need the items from [Install](#install), plus [Homebrew](https://brew.sh).

```sh
git clone https://github.com/sanyokkua/nfsu-xbox-port.git
cd nfsu-xbox-port
brew install cmake ninja
python3 -m venv .venv && .venv/bin/pip install 'capstone<6'
tools/build_deps.sh
/usr/bin/python3 -IB mac/copy_disc.py --game nfsu <your disc image> game/nfsu
GAME_XBE=game/nfsu/default.xbe tools/build_release.sh nfsu
tools/make_dmg.sh <your disc image>
```

The last command writes the installer (`.dmg`). Each step, tests and debugging: [Development](docs/development.md).

## What is in this repository

| Folder | What is inside |
|---|---|
| `games/nfsu/` | code and settings made for this game |
| `engine/` | the replacement for the Xbox: system, graphics, sound, controllers |
| `overlay/` | the settings menu |
| `installer/`, `mac/` | the installer and the steps it runs on your Mac |
| `tools/`, `tests/` | build tools and checks |
| `docs/` | documentation |

| Document | For |
|---|---|
| [Player guide](docs/player-guide.md) | all controls and settings, saves, folders, update, remove |
| [Troubleshooting](docs/troubleshooting.md) | known issues, solutions, how to report a problem |
| [Architecture](docs/architecture.md) | how the port works |
| [Development](docs/development.md) | build, run, test, release |
| [Game notes](docs/games/nfsu.md) | supported disc and checksums, facts about the game, fixes |
| [All documents](docs/README.md) | the full list, with the notes about each game |
| [Changelog](CHANGELOG.md) | what changed in each version |

This port is made with the [porting kit](https://github.com/sanyokkua/porting-kit), shared by all ports in this series.

## Credits

| Project | Author | Used for | License |
|---|---|---|---|
| [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) | sp00nz | translating the Xbox program and running it on a Mac | MIT |
| [xemu](https://github.com/xemu-project/xemu) | xemu team | sound chip | LGPL-2.1-or-later |
| [Capstone](https://github.com/capstone-engine/capstone) | Capstone team | reading the Xbox program | BSD-3-Clause |
| [SDL](https://github.com/libsdl-org/SDL), [sdl2-compat](https://github.com/libsdl-org/sdl2-compat) | SDL team | window, sound, controllers | Zlib |
| [Dear ImGui](https://github.com/ocornut/imgui) | Omar Cornut | drawing the settings menu | MIT |
| [Roboto](https://fonts.google.com/specimen/Roboto) | Google | font of the settings menu | Apache-2.0 |

Full list with license texts: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## License

The project is under the [MIT license](LICENSE), except the sound chip files from xemu, which are under [LGPL-2.1-or-later](LICENSES/LGPL-2.1-xemu.txt). Details: [NOTICE](NOTICE). The license covers this project's code only, not the game.

## Legal notice

This project is not affiliated with or endorsed by Electronic Arts or Microsoft. *Need for Speed* and *Underground* are trademarks of Electronic Arts Inc. Xbox is a trademark of Microsoft. All other trademarks belong to their owners.

This repository and its downloads contain no game code and no game files. You need your own legally obtained copy of the game. Please do not ask for game files.
