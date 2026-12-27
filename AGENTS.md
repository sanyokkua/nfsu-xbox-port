# AGENTS.md: Need for Speed: Underground (Xbox) for Mac

Instructions for AI agents and developers. Players: see [README.md](README.md).

## This port

| | |
|---|---|
| Game ids | the folders in `games/`: `nfsu` (binary `nfsu_recomp`) |
| Platform, engine | Xbox, EA Black Box engine; xboxrecomp translates `default.xbe`, own Metal renderer and Mac host |
| Version, state | see `VERSION`; released, playable |
| Default branch | `master` |
| Variables | `NFSU1_*` (game, installer), `RECOMP_*` (engine) |
| Sibling ports | NFS Underground 2 (`nfsu2-xbox-port`): same game engine; all Xbox ports: same shared code |
| GitHub description | Need for Speed: Underground (Xbox) as a native Apple Silicon Mac app. Unofficial, no game files. |
| GitHub topics | `macos` `apple-silicon` `static-recompilation` `recompilation` `game-port` `xbox` `need-for-speed` `nfs` `need-for-speed-underground` `metal` |

## Read before you work

1. [docs/README.md](docs/README.md): all documents. Always read the [game notes](docs/games/nfsu.md): disc, traps, addresses.
2. [docs/troubleshooting.md](docs/troubleshooting.md): what is known to be broken.
3. [docs/development.md](docs/development.md): build, test, diagnostics. [docs/architecture.md](docs/architecture.md): how it works.
4. For the cause and evidence of a fix: [docs/PORTING-nfsu.md](docs/PORTING-nfsu.md). For a setting:
   [docs/settings-audit-nfsu.md](docs/settings-audit-nfsu.md).
5. The porting kit (https://github.com/sanyokkua/porting-kit): `docs/shared-code.md`, `docs/documentation-standard.md`,
   `docs/platforms/xbox.md`, `docs/engines/nfs-blackbox.md`, `docs/games/nfs-underground-xbox.md`; when something fails,
   `docs/top-issues.md` and `docs/pitfalls.md`.

## Rules

- No game code or data in any commit or release (discs, executables, game files, translated C).
- No physics or gameplay change in the default. A setting may only make the game better; what cannot be proven is off by
  default and marked experimental. Choices rise from left to right, the original first.
- A change that can touch logic, clock, input or graphics commands: the seeded replay must stay identical before and
  after (step logs), and pictures at the same steps must match or each difference be explained.
- Throwaway `HOME` for every run of a built game or the installer (`RECOMP_NO_DIALOG=1` when scripted). Never touch real
  saves. Never run Windows executables. Stop only your own processes, by id, never by name pattern.
- Own code only: no code from other ports; ideas and facts may be used. Draw with Metal directly.
- Small commits on a feature branch. No push, tag, release or repository change without explicit approval, each time. No
  attribution lines in commits.
- Licence: MIT, except xemu's sound chip files (LGPL-2.1-or-later); keep every licence and credit (LICENSE, NOTICE,
  THIRD_PARTY_NOTICES.md).

## Shared code

- The files listed in `kit.lock` (under `engine/ overlay/ installer/ mac/ tools/ tests/ games/common/`) are the porting
  kit's and are **never edited here**.
- A shared fix goes into the kit first, with its test, then to all ports in batches (the kit's `tools/kit_sync.py pull <port>`).
  `tools/kit_check.py` fails while a shared file differs;
  `tools/make_dmg.sh` and `tools/publish_check.sh` run it.
- This repo owns: `games/nfsu/` (hooks, seeds, settings table, tests, upgrade, step lock, pads),
  `installer/installer.json`, `docs/`, README, CHANGELOG, VERSION, licences and notices.

## Commands

From the repo root; disc files go to the ignored `game/<id>/`. More: [docs/development.md](docs/development.md).

```sh
GAME_XBE=game/nfsu/default.xbe tools/build_release.sh nfsu   # translate and build
tools/relift.sh nfsu                                        # full translation again, stub check, rebuild
ctest --test-dir build/release/nfsu
RECOMP_NO_DIALOG=1 tools/smoke.sh nfsu 75                   # boot check with frame dumps
HOME=<scratch> tools/play.sh nfsu                           # play this build
installer/test.sh
.venv/bin/python -IB -m unittest discover -s tests -p 'test_*.py'
.venv/bin/python -IB -m unittest discover -s games/nfsu/tests -p 'test_*.py'
tools/make_dmg.sh <disc image>                               # installer DMG, checked for game code
python3 tools/kit_check.py .
tools/publish_check.sh                                       # before every push
```

## Traps

- Look at the smoke test's frame dumps: a run can pass and still draw the wrong picture.
- A replay counts as progress only while it is identical to its recording.
- One lift at a time, also across games: the toolkit's intermediate output folders are shared.
- After a lift: `RECOMP_GEN_DIR="$PWD/build/gen/nfsu" .venv/bin/python tools/stubcheck.py nfsu` (no stub may be real code),
  and `.venv/bin/python tools/switchaudit.py nfsu`.
- Proof route (the log, "Game clock"): `NFSU1_SEED=1234ABCD`, `NFSU1_PAD_STEPS`, `NFSU1_STEP_LOG`, once with the default
  lock and once with `NFSU1_FPS60=1`. Compare the old and the new build in the same mode: every racer, the race clock and the
  random state identical word by word.
- `NFSU1_SEED` is a proof tool only: never on for players.
- Take the workspace's game lock for timing and proof runs (`RECOMP_GAME_LOCK=<folder>` for `smoke.sh`); never SIGKILL a
  lock holder; give every worktree its own build folder.
- Frame Rate 60 changes the physics slightly: off by default, experimental; 120 fps is not offered.
- Credits changed: keep the About lines (`g_about`, `games/nfsu/options.cpp`), NOTICE and README Credits in step.

## Done means

Go through this list before you say that a piece of work is done:

- [ ] **Proven:** the problem was reproduced before the fix and is gone after it, at the reported place, in several runs. The evidence
      is in `docs/PORTING-nfsu.md`.
- [ ] **Checked:** tests, `tools/kit_check.py` and `tools/publish_check.sh` pass.
- [ ] **This repo's docs are right:** changelog, player guide, troubleshooting, game notes, settings audit, `.recomp*.json`; the
      README only when a player notices the change. Which file for what: the kit's `docs/documentation-standard.md`, section 10.
- [ ] **The porting kit has what you learned:** each finding and fix another port can use, in the kit's `docs/games/`,
      `docs/engines/`, `docs/platforms/`, `docs/top-issues.md` or `docs/lessons-learned.md`. Do it now, not at the end of the project.
- [ ] **Cleaned up:** your build folders, logs, captures, copies of game files, worktrees and merged branches are gone, and
      `git status` is empty. Not yours, or not sure: leave it and say so. Never delete disc images, saves or recordings.
- [ ] **Reported:** what was not checked, and which branches are not pushed.
