# AGENTS.md: NFS Underground (Xbox) for Mac

*Need for Speed: Underground* (Xbox, USA) as a native Apple Silicon macOS app, by static recompilation: xboxrecomp's
lifter turns the game's `default.xbe` into C, a runtime stands in for the Xbox (kernel, NV2A graphics chip, audio, USB pad),
a Metal renderer and a Mac host draw and run it. The player supplies their own disc image; the DMG holds no game code.
Read [README.md](README.md) first (Known issues and limits), then [docs/PORTING.md](docs/PORTING.md) (how it was made, the
evidence, the licence blockers) and [docs/settings-audit.md](docs/settings-audit.md). Method, platform and engine notes:
the porting kit (https://github.com/sanyokkua/porting-kit): `docs/games/nfs-underground-xbox.md`,
`docs/platforms/xbox.md`, `docs/engines/nfs-blackbox.md`, `docs/migration.md`.

## Status (0.2.4 unreleased, 2026-12-21)

| Area | Status |
|---|---|
| Boot, menus, movies, Quick Race | work on an M1 Pro, macOS 27 |
| Game speed | the Xbox's step lock: 30 steps a second, bit-identical races (determinism runs, `docs/PORTING.md` "Game clock") |
| 60 fps tweak | experimental, off by default, physics differ about 1-3 % |
| Settings menu (kit overlay) | all 16 rows proven or marked in `docs/settings-audit.md`; every row live (no restart); overlay byte-identical to HP1's (main f35becf): pointer hidden at once over the game's picture, settings.ini holds only changed rows, Resolution Scale with sizes, tiers and a first-run step from the display capped at the measured smooth step (7x) |
| Pause from the menu | in a driven race only; not before the green light (the title takes Start there, but no pause signal is known yet), not in a drag race's last seconds |
| Shared engine | 0.2.4 took HP1's engine review fixes (PORTING "HP1 engine review and shared UX fixes"; the seeded race stays identical, also under CPU load); 0.2.2 took the FlatOut port's lifter, kernel, renderer, APU, menu and tool fixes; the seeded race is identical to 0.2.1 (30 and 60 fps); NFSU keeps its LFE (`docs/PORTING.md` "Backport from FlatOut"); the new sound is not yet heard by a person |
| Installer (kit) | HP1's (schema 2, one game `nfsu1`, Finish whole, refuses while the game runs); Swift tests 143/143; 0.2.4 DMG: a clean headless install and an upgrade over 0.2.3 (saves and changed settings byte-identical) checked |
| Own code | renderer, effects, Mac host, kernel, executor, USB written again (clean room); hooks written from facts |
| Not done | Career played but not to the end; only a PS4 pad tested; performance measured on one M1 Pro only (`docs/PORTING.md` "Performance"); remaining unlicensed upstream (below) |

## Layout

- `engine/`: `src/` the game's hooks (`nfsu1_*.c`), the Mac host (`src/apple/`), the options table
  (`src/overlay/nfsu1_options.cpp`); `xboxrecomp/` the runtime and lifter (sp00nz's, with nfsu1-sw's and our changes);
  `gen/` the translated code (ignored, never committed); `config/` seeds.
- `overlay/` the kit's settings menu (Dear ImGui, Roboto). `installer/`, `mac/` the kit's installer app, its probe and the
  scripts it runs on the player's Mac (disc check, import, build, icon, app). `tools/` dependencies, release build, smoke,
  play, bench, DMG, publish check. `tests/` DMG and script tests. `docs/` porting log, settings audit, research.
- The binary keeps the name `nfsu2_recomp` and the shared glue its `NFSU2_*` variables (nfsu1-sw is a fork of nfsu2-sw); the
  installer and regen use `NFSU1_*`.

## Build, test, DMG

- Dependencies: `tools/build_deps.sh` (SDL3, sdl2-compat into `build/deps`); `python3 -m venv .venv && .venv/bin/pip install 'capstone<6'`.
- Build: `tools/build_release.sh` (translate, stub check, build; stops when a stub is real code). Tests: `ctest` in the build
  folder; installer: `installer/test.sh`.
- Boot check: `tools/smoke.sh` (75 s). Play: `tools/play.sh`. Frame times: `tools/bench.sh <binary> <stage> <label>` on a quiet Mac.
- DMG: `tools/make_dmg.sh`, checked by `tests/dmg_no_game_code.sh`. Before every commit and push: `tools/publish_check.sh`.

## Working rules

- **Shared game lock.** One game process at a time on this Mac, across all sessions and worktrees: take the workspace's
  lock directory (`scratch/nfsu-game.lock`, made with `mkdir`; if it exists, wait) before starting the game and remove it
  when the process has exited. Give every worktree its own build folder.
- **Throwaway `HOME`** for every run of the built game or the installer; set `NFSU1_PLAYER_DIR` / `NFSU2_GAME_DIR` to a copy of
  the disc. Never touch `~/Library/Application Support/NFS Underground` of the owner or anything in the games folder.
- **No game code or data** in a commit or release: no discs, `default.xbe`, `engine/gen/`, game files. Never run anything
  from an untrusted unpacked copy.
- **Clean-room rule for foreign code.** Do not copy, translate or "adapt" code from other ports (nfsu2-ios, nfsu1-android, the
  nfsu2-xbox-port and other Xbox ports' engines, any other port) into this repo. Ideas and facts may be used; a change
  that would come from their code is written from a behaviour description by someone who has not seen that code (method:
  porting kit `docs/migration.md`, "Removing other ports' code"). Recompilers, emulators and maintained MIT libraries stay,
  credited. Keep NOTICE, THIRD_PARTY_NOTICES.md and the README's Thanks in step with what is really in the tree.
- **Determinism check before merging engine changes** (anything in `engine/src`, `engine/xboxrecomp`, the lifter or the
  overlay glue that can touch the game's logic, clock, input or graphics commands): run the step-log route from
  `docs/PORTING.md` ("Game clock", "Evidence") with the build before and after (`NFSU1_SEED=1234ABCD`, `NFSU1_PAD_STEPS`,
  `NFSU1_STEP_LOG`, default lock and `NFSU2_FPS60=1`): every racer, the race clock and the random state must be identical word
  by word. Static frames (`RECOMP_GL_DUMP`) of the same route must match pixel for pixel where the route is deterministic.
  Any difference is a bug until explained. No physics or gameplay change: a 60 fps tweak is the only, labelled exception.
- **A setting may only make the game better, never worse.** What cannot be proven goes off by default and is marked
  experimental. Choices rise from left to right, the original first. Keep `docs/settings-audit.md` equal to the README table.
- **Copy protection:** none to remove here. Do not add anything about it.
- Measure before claiming; say what was not verified. A fix that removes a feature is not a fix. Facts, absolute dates, no
  local paths or personal data in docs.
- **Git:** small commits on a feature branch; local merges into `master` are fine; `tools/publish_check.sh` before each
  commit. Push, tag, release or a visibility change only with the owner's explicit OK, each time. No attribution lines in commits.

## Docs to update after each piece of work

`README.md` (status table, Known issues and limits, settings table), `CHANGELOG.md`, `VERSION` and `installer/installer.json`
(same version), `docs/PORTING.md` (cause, fix, evidence, licence blockers), `docs/settings-audit.md` for changed rows,
`.recomp.json` (validate against https://recomp.fyi/schema/v1.json), `NOTICE` and `THIRD_PARTY_NOTICES.md` for credits,
and the porting kit's `docs/games/nfs-underground-xbox.md` and the generic lessons.

## Licence blockers (details: `docs/PORTING.md`, "GPL and licence blockers")

- nfsu1-sw (lifter and runtime fixes) and nfsu2-ios (generic engine changes, as far as they remain): no license file
  upstream; used with credit under GPL-3.0-or-later. Write them again, or get the authors' leave, before any other licence.
- xemu's APU in xboxrecomp: LGPL-2.1-or-later; keep it relinkable (object files in the installer kit).
- cherepavel's nfsu1-android is GPL-3.0-or-later: ideas only, no code.

## Links

- Releases: https://github.com/sanyokkua/nfsu-xbox-port/releases
- Other Xbox port of the same engine: https://github.com/sanyokkua/nfsu2-xbox-port
