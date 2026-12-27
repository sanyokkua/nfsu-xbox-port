# Development

Build, run, test and release. How the parts fit together: [Architecture](architecture.md). Rules: [AGENTS.md](../AGENTS.md).

## What you need

- A Mac with Apple Silicon, macOS 15 or newer, Apple's Command Line Tools and [Homebrew](https://brew.sh).
- Your own disc image of the supported version ([game notes](games/nfsu.md#supported-discs)).

## Build and run

From the root of the repository. Disc files go to the ignored folder `game/<id>/`.

```sh
brew install cmake ninja
python3 -m venv .venv && .venv/bin/pip install 'capstone<6' pytest
tools/build_deps.sh                                          # SDL into build/deps
/usr/bin/python3 -IB mac/copy_disc.py --game nfsu <disc image> game/nfsu
GAME_XBE=game/nfsu/default.xbe tools/build_release.sh nfsu   # translate and build
HOME=<throwaway folder> tools/play.sh nfsu                  # play this build
```

After a change to the seeds or the translator:

```sh
tools/relift.sh nfsu                                        # full translation again, stub check, rebuild
RECOMP_GEN_DIR="$PWD/build/gen/nfsu" .venv/bin/python tools/stubcheck.py nfsu
.venv/bin/python tools/switchaudit.py nfsu
```

## Tests

```sh
ctest --test-dir build/release/nfsu
RECOMP_NO_DIALOG=1 tools/smoke.sh nfsu 75                   # start the game; look at the pictures it saves
tools/record_play.sh nfsu <folder>                          # record a session
tools/record_play.sh --replay nfsu <folder>                 # IDENTICAL, or the first step that differs
installer/test.sh
.venv/bin/python -IB -m unittest discover -s tests -p 'test_*.py'
.venv/bin/python -IB -m unittest discover -s games/nfsu/tests -p 'test_*.py'
(cd engine/xboxrecomp && ../../.venv/bin/python -m pytest tools/recomp tools/disasm)
```

For a proof that a race did not change: the proof route in [AGENTS.md](../AGENTS.md#traps), with an example in
[step-lock-30.md](research/step-lock-30.md#files-and-how-to-reproduce).

## Diagnostics

| Variable | What it does |
|---|---|
| `NFSU1_NO_UI=1` | the installer without a window |
| `NFSU1_IMPORT_ISO`, `NFSU1_INSTALL_DIR`, `NFSU1_DATA_DIR` | its disc image, the folder for the app, the folder of the game files. With a throwaway `HOME` it stops unless `NFSU1_INSTALL_DIR` is set |
| `NFSU1_ACTION` | `install`, `rebuild` or `remove` |
| `NFSU1_DELETE_SAVES=1` | `remove` deletes saves and settings too |
| `NFSU1_STOP_AFTER=<step>` | stop after an install step |
| `NFSU1_OVERLAY_SCRIPT="<seconds>:<action>,..."` | drive the settings menu |
| `NFSU1_OVERLAY_SHOT=<prefix>` | where `shot` in that script saves its pictures |
| `RECOMP_NO_DIALOG=1` | a fatal message goes to the log, not to a window |
| `RECOMP_GAME_DIR` | the folder with the game's files (a test run) |
| `RECOMP_GAME_LOCK=<folder>` | `smoke.sh` waits for this lock: one game at a time |
| `RECOMP_FPS_LOG=1`, `RECOMP_FRAME_CSV=<file>` | frame times |
| `RECOMP_GL_DUMP=<prefix>,<every n>` | save frames |
| `RECOMP_PAD_SCRIPT`, `RECOMP_PAD_PRESS` | scripted controller input |
| `NFSU1_SEED=<hex>` | fixed start of the random state, for proofs only |
| `NFSU1_PAD_STEPS` | input at fixed steps, counted from the green light |
| `NFSU1_STEP_LOG=<file>` | one line per game step; measured times in it differ between runs |
| `NFSU1_SHOTS=<stem>:<step>,...` | pictures at fixed steps, counted from the start of the intro |
| `NFSU1_PAD_RECORD`, `NFSU1_PAD_REPLAY` | record and replay the controller |
| `NFSU1_PAUSE_TEST`, `NFSU1_PROBE`, `NFSU1_STALL` | proof tools ([log](PORTING-nfsu.md#game-clock-xbox-step-lock)) |
| `NFSU1_FPS60=1`, `NFSU1_DETAIL_DISTANCE` | set a settings row |
| `NFSU1_AUTOLOAD=1` | load the newest profile at the start |
| `NFSU1_R3_NEXT_SONG=1` | right stick click plays the next song in a race |

## Make the installer

```sh
tools/make_dmg.sh <disc image>   # needs committed files; checks that no game code is inside
```

It writes `build/dmg/NFS-Underground-<version>.dmg` and its `.sha256`.

## Release

1. Change the version in `VERSION`, `installer/installer.json` and `README.md`, and write `CHANGELOG.md`.
2. `python3 tools/kit_check.py .` and `tools/publish_check.sh`.
3. In the porting kit: `/usr/bin/python3 -IB tools/docs_check.py --release <this repo>`.
4. Make the installer, install from it with a throwaway `HOME`, play.
5. Push, tag and release only after explicit approval. The release also needs a copy named `NFS-Underground.dmg`: the README's download
   link uses that name.

The full list: the porting kit's [release-and-installer.md](https://github.com/sanyokkua/porting-kit/blob/main/docs/release-and-installer.md).
