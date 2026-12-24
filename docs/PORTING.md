# How the port was made

A log of the steps, the decisions and what went wrong. It follows the NFS Underground 2 port
([nfsu2-xbox-port](https://github.com/sanyokkua/nfsu2-xbox-port), its `docs/PORTING.md`), which was made first with the same
engine; this file says where NFSU1 differs.

**How to read it.** Sections 1 to 5 and "Verification" are the 0.1.x record (2026-11-19 to 2026-11-28): the host, the renderer,
the old bash installer and the old overlay they describe have since been replaced (see the next section). Sections from
"Settings overlay of the porting kit" on are the 0.2.0 work, newest last. Function count: 12,948 since 0.2.2 (12,899 at the first lift,
13,009 after the 79 seeds of 0.1.2/0.1.3, 13,016 in 0.2.1; 0.2.2 dropped 72 false starts and seeded 3, "Backport from
FlatOut").

## The porting kit's shared code (2026-12-24, 0.2.5)

`engine/`, `overlay/`, `installer/`, `mac/`, `tools/`, `tests/` and `games/common/` are now a byte-identical copy of the
porting kit's `shared/` (`kit.lock` names the kit commit, `tools/kit_check.py` checks it; 90 files the kit does not have were
removed: unused parts of the vendored toolkit, two bench tools that needed route files no longer kept). The game's own code is in
`games/nfsu/`. It was moved there first with the old engine, which changed nothing: the generated C was equal, and so were the
seeded race's step logs (4,653 race steps at 30 fps, 3,602 with the 60 fps tweak).

**Names.** The binary is `nfsu_recomp` (was `nfsu2_recomp`). The engine's variables `NFSU2_X` are `RECOMP_X`; the game's own are
`NFSU1_X`: `NFSU2_FPS60` and `NFSU2_DETAIL_DISTANCE` (settings rows), `RECOMP_HORPLUS`, `RECOMP_HUD_WIDE`, `RECOMP_FE_YAW` and
`RECOMP_TIMER_WATCH` (test switches of the hooks). Dropped: `NFSU2_FPS_CAP` (worked only with the step lock off), `NFSU2_SQUARE`
(a second switch over the Square Pixels row), `NFSU1_FREEZE` and `NFSU1_DEBUG_CTL` (developer tools on renderer hooks the shared
engine does not have). `games/nfsu/installer/` renames the keys of an existing `settings.ini` (0.1.x and 0.2.x), keeps the old
file as `settings-before-0.2.5.ini`, and can run twice.

Changes for this game:
- **Lifter:** 12,945 functions as before; the text of 1,414 differs from 0.2.4's lift.
- **Enter** is A only (it was A and Start).
- **Picture:** the shape now travels with its frame. `sub_001CF6C0` is D3D's public Swap; its hook reports the frame's end and
  then calls the lifted code. Checked by eye with Picture changed in a menu (16:9 to 4:3) and in a race (4:3 to Screen), with
  the step lock on and off.

Seeded Quick Race (`NFSU1_SEED=1234ABCD`, `NFSU1_PAD_STEPS`), step logs of 0.2.4 and this tree, same Mac: identical over
4,124 race steps at 30 fps and over 4,162 with the 60 fps tweak (both builds at 1x: at 5x the old build drops frames in the
menus, so its wall-timed presses reach another race).

Sound, two things this game needed in the shared code:
- A music buffer has three voices, and each must get its turn to report that it stopped, else the game waits forever on its way
  into a race. The shared engine now serves them in turn.
- **LFE:** `game.c` calls `mcpx_apu_set_lfe_gain(0.70710678f)` before the boot. Checked in the first 55 s of movies with every other
  bus muted (a test build): the output is the LFE bus less 3.0 dB in each 5 s window (-29.0 to -62.5 dBFS), and silent without the
  call. In the real build each bus has 0.2.4's level to within 0.7 dB where it is
  above -45 dBFS (quieter windows differ more: two runs do not start their windows on the same sample).

Pictures: this tree's picture at race step 300 differs from 0.2.4's at step 301 by one pixel by one level out of 255 (1707x960,
the shared picture tool takes a frame at another moment than 0.2.4's); title, menus and four race pictures were compared by eye.

**Final kit (6abe594) and the 0.2.5 DMG.** The runtime's own threads now get their memory block from the thread that makes them,
so the game's heap starts in the same order each time. The seeded race at 60 fps is still 0.2.4's, over 4,162 race steps; at 30 fps
over 1,340 and 1,345 steps (Picture 16:9 and 4:3). Race pictures at steps 300 and 900 against 0.2.4's 301 and 901, 2x: equal at
16:9; at 4:3 step 300 differs by at most 2 levels in blue, step 900 is equal. Installer cases from the DMG, headless, throwaway
HOMEs: install; Stop after the translation (only the log stays); Rebuild (every file the same but the two records with the
date); Remove with the saves kept and with them deleted (other files in the same folders stay); Rebuild and Remove refused while
the game runs; a wrong disc refused; a copied install refused for Rebuild, Remove and install (the original's 442 files unchanged);
update from the released 0.2.4 with seven changed settings, a changed key, the Options > Camera file and a driver profile made in
0.2.4: all there, and the profile loads. Not checked: the installer's window, a person's ear.

A `settings.ini` written by 0.2.4's own menu (Window, 4:3, Show FPS, its corner, volume 80 %) came through the upgrade
with each value, and the new build read it and left it unchanged; the save files stayed where they were.

## Migration to kit principles (0.2.0)

**Cause.** The porting kit settled three principles after the first ports (porting kit, `docs/principles.md` and
`docs/migration.md`): the **kit's installer** instead of a port-made bash installer, the **kit's
settings overlay** instead of a port-made menu, and **own code**: no code from other ports. This repo had all three problems:
the Mac host, the Metal renderer and its effects, the pushbuffer executor, the USB pad and the guest kernel and timing code
came from nfsu2-ios, NFSU2Deadware and nfsu1-sw (nfsu2-ios and nfsu1-sw have no license file); the installer was the NFSU2 port's bash script
and the menu its Dear ImGui widget; and the game's step followed the Mac's frame time, so the physics changed with the frame
rate. The migration branch is `migrate/kit-installer-overlay`.

**Fix.** Each in a section below:

| Part | What | Section |
|---|---|---|
| Installer | the kit's SwiftUI installer, `installer/installer.json`, `installer/install_steps.sh` (saves moved to `saves/xboxrecomp`, old settings keys mapped, `install.json` and `paths.ini`) | [4](#4-a-self-contained-repository-and-the-installer) (old), `installer/README.md` |
| Settings menu | the kit's overlay (`overlay/`) and this port's table | [Settings overlay of the porting kit](#settings-overlay-of-the-porting-kit-2026-12-14), [Settings audit](#settings-audit-2026-12-15) |
| Pause | the menu pauses a driven race | [Pause](#pause-the-settings-menu-pauses-a-race-2026-12-15) |
| Game clock | the Xbox's step lock, the 60 fps tweak, the step clock | [Game clock](#game-clock-xbox-step-lock-2026-12-15) |
| Smoother picture | present pacing | [Present pacing](#present-pacing-every-frame-for-whole-refreshes-2026-12-15) |
| Own code | effects, renderer, Mac host, USB and pad, pushbuffer executor, guest kernel | [effects](#own-picture-effects-2026-12-14), [renderer](#own-metal-renderer-2026-12-14), [host](#own-mac-host-2026-12-15), [USB](#own-usb-and-pad-code-2026-12-15), [executor](#own-pushbuffer-executor-2026-12-15), [kernel](#own-guest-kernel-code-2026-12-15) |

**Evidence.** Per section, in the tables there. The common method: a throwaway `HOME`, a baseline binary built from the commit
before each removal, one scripted route (a Quick Race of 95 s) compared by pixel on static frames, step logs with a fixed seed
compared word by word (the Xbox step lock: 5365 and 10362 green steps identical, also with host stalls of 150-300 ms), unit
tests that can fail (CTest 15 to 18 tests, one more for each package), and a name gate against a blocklist kept outside the
repository (0 hits per package, the one exception noted in "Own Mac host"). The installer's Swift tests: 101 tests in 17 suites
pass (run 2026-12-15 for this documentation). **Played by the owner on 2026-12-15:** Quick Race in several modes and Career at 30 and 60 fps with a PS4 pad (vibration
works). **Not proven, as a whole:** keyboard play by a person, Career to the end, Macs other than the M1 Pro (see "Performance"), and that the gates
(identifier and structure checks) show no copying beyond what the reviews found.

## GPL and licence blockers

What stops this project from being cleanly under one licence, as of 2026-12-15. Nothing here is a legal opinion.

| Item | Where | Licence | State |
|---|---|---|---|
| nfsu1-sw by antoxa2584x: the lifter fixes (`engine/xboxrecomp/tools/disasm`, e.g. the D3D-immediate and jcc-target rules), and the runtime fixes that remain in `engine/xboxrecomp` | `engine/` (from `d597e08f`) | **none upstream** (no license file) | **blocker.** Used with credit under this project's GPL-3.0-or-later; the authors have not granted that. Fix: ask the author, or write the parts again. The hooks, the seed notes, the guest kernel and timing code are already ours |
| nfsu2-ios by myUdav4iik: generic engine changes in `engine/xboxrecomp` (from `85d2cbf`), as far as they remain | `engine/xboxrecomp` | **none upstream** | **blocker**, size unmeasured. The Apple host, the Metal renderer, the executor additions, the USB additions and the kernel parts are removed; what else remains was not counted after the last rewrite (last gate results: 0 hits in `src/nv2a_metal`, `src/apple`, `src/usb`, `src/input`, `src/d3d` and the executor files; `src/platform/win32_compat.c` had 92 hits before its rewrite and the gate was not run again on the whole tree after the last merge) |
| xemu's MCPX audio (the APU) and its type shim in xboxrecomp | `engine/xboxrecomp/src/apu` | **LGPL-2.1-or-later** | not a blocker for GPL-3.0-or-later, but it must stay relinkable: the installer ships it as object files and links it on the player's Mac (`LICENSES/LGPL-2.1-xemu.txt`) |
| cherepavel's nfsu1-android (timer watchdog, R3 = next song, flip-retire read, KeSetTimer race, PulseEvent, 16:9 HUD) | ideas only | GPL-3.0-or-later | no code taken; our code was written from behaviour descriptions. Keep it that way |
| NFSU2Deadware by LeoDeadware | none left | MIT | removed (renderer and effects rewritten); thanked in the README |
| sp00nz's xboxrecomp | `engine/xboxrecomp` | MIT | fine; keep the headers |
| reUndr-ps5 (disc check idea), Dear ImGui, Roboto, Capstone, SDL, sdl2-compat | see `THIRD_PARTY_NOTICES.md` | MIT, MIT, Apache-2.0, BSD-3-Clause, Zlib | fine |

To make the whole tree MIT (as the kit's principle wants), the two "none upstream" rows must be cleared first; xemu's LGPL part
stays separate either way.

## Sources (pinned)

| What | Where | Pin |
|---|---|---|
| Base | [antoxa2584x/nfsu1-sw](https://github.com/antoxa2584x/nfsu1-sw), branch `main` | `d597e08f` (v0.4.0, Linux and Switch; a fork of nfsu2-sw) |
| At first the Apple host, the Metal renderer and generic engine changes (the host and the renderer are replaced by our own, see "Own Mac host" and "Own Metal renderer"; what generic changes remain is a licence blocker above) | [myUdav4iik/nfsu2-ios](https://github.com/myUdav4iik/nfsu2-ios), branch `ios` | `85d2cbf` |
| At first the engine patches, the overlay menu and the installer (0.1.x). The overlay and the installer are now the porting kit's; none of the NFSU2 port's Metal patches (NFSU2Deadware's) is left, see "Own Metal renderer" | [sanyokkua/nfsu2-xbox-port](https://github.com/sanyokkua/nfsu2-xbox-port) | v0.1.0 |
| Disc | Xbox USA, `default.xbe` title `0x45410047`, XDK 5558, entry `0x164356`, `.text` 1,819,996 bytes | section digests in `mac/xbe_check.py` |

No NFSU1 Mac, Metal or iOS port existed when this started (2026-11-19): nfsu1-sw runs on Linux and the Switch with OpenGL or
Vulkan. reUndr-ps5 (bystritskiy) is a PS5 port of the same tree; only its disc check idea is used here.

## 1. The disc

- The ISO is a stripped XISO: `python -m tools.xiso unpack` (xboxrecomp's) or `mac/xdvdfs.py` (our own reader) extract it.
- **Whole-file hashes don't identify the disc.** This disc's `default.xbe` has a different SHA-256 than reUndr-ps5's reference,
  but all ten stored section digests match it. Its `.text` doesn't match its own stored digest: a few bytes were patched by the
  tool that made the image (extract-xiso's media patch). So the check (`mac/xbe_check.py`, after reUndr's `xbe_check.c`) compares
  the title ID, each section's size and stored digest, and the data of every section but `.text`; it reports `.text` as
  pristine or media/region-patched. The NFSU2 executable is refused (another title), as is any other build.

## 2. Lift and build (first day)

- **Lift:** nfsu1-sw's `tools/regen.sh` needed nfsu2-ios's hunk that writes the XBE parser's analysis JSON before the disassembly
  (patch 0001; without it: "Analysis JSON not found"). Then: 82 s on the M1 Pro, 12,899 of 12,901 functions (13,009 since the seeds of 3d and 3e), 0 failed, 52 C files
  (81 MB), 77 unresolved call targets stubbed. Run it with `bash` (the file wasn't executable).
- **Apple host and Metal (patch 0002):** nfsu1-sw is a fork of nfsu2-sw and keeps its renderer interface
  (`kernel/nv2a_backend.h` is identical), so nfsu2-ios's generic delta over nfsu2-sw (`git diff d3bbc30 85d2cbf`, without iOS
  files) applied directly; `src/main.c` and `CMakeLists.txt` were edited by hand (NFSU1's entry point kept). First build: 12 s.
- **Boot:** menus on Metal at once; a scripted Quick Race (nfsu1-sw's `RECOMP_PAD_SCRIPT`) rendered correctly at a steady 60 fps
  (nfsu1-sw's flip-interval wrapper: `[fps] flip interval 2 -> 1 vblank`). The user then played with a gamepad: fine.

## 3. The NFS Underground 2 port's engine (patch 0007)

The NFSU2 port, released meanwhile, had NFSU2Deadware's Metal work, an overlay settings menu, a player folder and the installer.
The two trees were compared file by file (nfsu1-sw's `xboxrecomp/` against the NFSU2 port's `engine/xboxrecomp/`, 46 files):

- **The lifter differs and stays nfsu1-sw's.** nfsu2-ios and the NFSU2 port never changed `xboxrecomp/tools`; nfsu1-sw has
  NFSU1's own fixes there (D3D push-buffer immediates taken for function starts, jcc targets taken for gap prologues).
- **The runtime got both.** The NFSU2 port's changes since `85d2cbf` (rebuilt as a commit on `85d2cbf` from its `engine/`) were
  applied with `git apply --3way` on nfsu1-sw: generic paths only (`xboxrecomp/src`, `src/apple`, `src/overlay` but its options
  table, `third_party`). Two conflicts: `kernel_bridge.c` (nfsu1-sw locks the vblank to the display's vsync; NFSU2 added a fine
  timer wait: both kept, the wait in the timer branch) and `usb_gamepad.c` (two different hooks: both kept; the USB files
  were later written again, see "Own USB and pad code").
- **Not taken, because they hook NFSU2's own code** (addresses in its `.text`/`.data`): 120 fps (the title's vblank counter and
  step floor), the game step locked to the display, draw distance, car LOD distances, the six reflection faces every frame, hold A
  to skip movies, HUD moved to the visible edges (`hud_wide.c`), PlayStation button glyphs (texture hashes). Each needs NFSU1's
  equivalents found first. Draw distance and car LOD distances were found for NFSU1 on 2026-12-15 (see "Detail distance").
- **NFSU1's options:** nfsu1-sw already had NFSU2's Video rows on its Options > Camera screen (Car Reflections, Resolution Scale,
  Anti-Aliasing, Anisotropic, Square Pixels), for its Vulkan build only. Metal reads the same variables, so they are on for Metal
  too, with a 4x step (the Metal default, as in NFSU2) and `nfsu1_option_get/set` for the menu (`src/overlay/nfsu1_options.c`).
- **Mach-O and weak references:** the NFSU2 code declares two hooks weak (`xbox_after_vblank_dpc`, `nfsu2_skip_progress`) and NFSU2
  defines them; with no definition the link fails ("Undefined symbols"), so the runtime now has weak no-op definitions.
- **16:10 screens:** NFSU2's presenter fills a 16:10 Mac screen by cutting the 16:9 picture's sides and moves NFSU2's HUD inward.
  NFSU1's HUD reaches the picture's edges (laps top left, speedometer bottom right) and has no mover, so NFSU1 shows the whole
  picture with thin bars by default (`NFSU2_SCREEN=fit`). Fill (the cut) was removed on 2026-12-15: see "Picture shape".
- A first Settings window (patch 0006, an AppKit panel) taught one thing: SDL's menu already has a **Settings…** item that does
  nothing, so adding one gives two, and Cmd+, goes to SDL's. The NFSU2 port takes SDL's item over; so does the menu here.

## 3b. Lifter: x87 80-bit operands (2026-11-23)

From the Harry Potter Chamber of Secrets port: `fld xword ptr [m80]` was lifted as a 4-byte float (`fp_push(MEMF(..)); /* fld */`)
and `fstp m80` as a no-op. The C runtime's asin/acos load π/2 that way for |x| = 1 and got ≈ 0 (in CoS the player's heading came
out 90° off). The lifter now emits `recomp_ld_f80` / `recomp_st_f80` (`recomp_types.h`, after `MEMF`/`MEMD`; this tree has no
`recomp_cvt_si`), with a unit test. NFSU1: 12 loads changed to `/* fld tbyte */`, no m80 stores. Relift, build, `tools/smoke.sh`
and a scripted Quick Race (`RECOMP_PAD_PRESS=0x10,2500,200` plus `a` every 2.5 s from 21 s in `RECOMP_PAD_SCRIPT`) pass.

## 3c. Engine fixes from the Chamber of Secrets port (2026-11-23, 0.1.2)

From `hpcos-xbox-port` (its notes: XBOX360_PORTING_NOTES.md section 14), commits a7c6fd4, de1e35e, 2587e78, e8c7e09,
eaa3bff, cbcb224:

- **Texture border colour in the shader** (CoS `ca756e0`): border addressing (mode 4) samples clamp-to-edge and the fragment
  shader returns the stage's `SET_TEXTURE_BORDER_COLOR` outside [0, 1] (`nv2a_samp`, `Nv2aMslFs.bc/bm`). A `[metal] border
  addressing` line names each stage and colour a title uses. Checked: a scripted Quick Race (START every 2.5 s, then A every
  2.5 s from 21 s, 100 s): no stage with border addressing (the old sampler gave transparent black); race frames before and
  after are the same picture at a different moment of the race.
- **LB = White, RB = Black** and the **press latch** (CoS `dcc5179`, `12f88fc`): the bumpers were swapped in
  `xinput_device.c` in every port of this engine; the keyboard keeps Q = White, E = Black (`apple_keyboard.c`). Presses are
  latched from SDL's controller events between two reads (`RECOMP_PAD_LATCH=0` off) and held for `RECOMP_PAD_MIN_READS`
  reads (default 2). `RECOMP_PAD_SCRIPT` does not go through SDL events, so scripted runs do not exercise the latch; needs a
  pad in a play test.
- **Runtime** (CoS `dcc5179`, `f38f328`, `cf6d9c2`): the handle table under a spinlock; a read on a handle closed within 2 s
  returns `STATUS_END_OF_FILE`; `NtSetEvent` waits (2 ms at most) until the waiter it releases has queued for the guest lock
  (`RECOMP_WAKE_HANDOFF=0` off, `RECOMP_EVT_TRACE=1`).
- **No feedback copy** for a render target bound on a stage no combiner reads (CoS `9178756`, `nv2a_psh_reads_tex`).
- **Not ported:** NFSU1 uses no W-buffer depth; it enables the fog unit only as linear fog with params 1, 1, where the fog
  factor is the coordinate the vertex program writes, as drawn already. The CoS fog unit is not ported. This tree counts
  event waiters already (`ev_waiters`, its PulseEvent fix), so `w32_event_waiters` reads that. The InsertCallback latch hold
  is not needed: this tree has no clear-value latch (only CoS's XDK 5028 calls back through it). Viewport constants 58/59
  from `SET_VIEWPORT_*`: this XDK writes the constants itself. The worker wait, loader callbacks, file-cache hold,
  DirectSound address tag, 2D tile seams, cutscene skip and left-stick range are CoS's own code or tuning.
- Verified: `cmake --build build/release`; `tools/smoke.sh` OK; the Metal shader test (448 shader pairs, 48 recorded by the
  run, 0 failures (the NFSU2 port's test built against this tree)); frame throughput as before. The runtime's own unit tests
  (`engine/xboxrecomp/tests/kernel_*`) need `pkg-config`, not installed on this Mac: not run.

## 3d. Missed functions and runtime lifetime fixes from the Chamber of Secrets port (2026-11-24, 0.1.2)

From `hpcos-xbox-port` `58773a1`, `33a2b93` and the stub check of `6ce58e0`.

- **Empty stubs that were real code.** `engine/gen/recomp_stubs_unresolved.c` gives every direct jump or call target the
  disassembler did not find as a function an empty body (`g_esp += 4`, or `4 + N` for one ending in `ret N`). For a real
  instruction start the work never runs: a shared exit (`pop edi; pop esi; ret`) leaves the caller with its stack and
  registers wrong. `tools/stubcheck.py` (capstone, `.venv`) classes each stub: `BOUNDARY` (an instruction start inside a
  detected function) and `code` (between functions, in .text/D3D/XGRPH/DSOUND/XPP) are real and get seeded; `mid-insn`,
  `pad` (int3 padding, reached only from a jump table the lifter decoded as code, e.g. inside `sub_0010C0D0`) and `data`
  are harmless. Unlike CoS's copy it reads the XBE itself, takes the code ranges from the section headers and also checks
  the `ret N` stubs. Seeding splits a function, which turns its internal jumps into new stubs, so it took 4 passes:
  41 + 31 + 5 + 2 = **79 seeds** (`engine/config/seed_functions.json`, now 87); 77 stubs -> 36, 0 real. Shared exits among them:
  0x5BBD3, 0x80029, 0xA0136, 0x10C0AA, 0x1CFFF4/F6, 0x602DC; most others are loop heads and branch targets in functions the
  disassembler cut in two (0x20346, 0x41CF6, 0x1B7C19-0x1B8740). `tools/relift.sh`
  (new: full regen, stub check, build) and `tools/build_release.sh` stop when a stub is real code.
- **Skipped wild call** (`recomp_icall_skip_esp`, `recomp_types.h`): at a site followed by `add esp, N` only the return
  address is popped. Here esp is passed in, not read from the global: a leaf function keeps esp in a local.
- **Handles and objects** (`win32_compat.c`): `obj_get` takes a reference for reads, writes (`w32_handle_get_fd` /
  `w32_handle_put`) and `WaitForSingleObject`; open handles are counted apart from references, a handle closes once,
  `obj_from` refuses a closed object, `DuplicateHandle` adds a handle; registry 262144 slots, logged when full.
  `NtReadFile`/`NtWriteFile` at an offset are one `pread`/`pwrite` (the errno survives the release). Fits this tree's
  2587e78: a read on a just-closed handle still gets `INVALID_HANDLE` from here and the bridge's 2 s end-of-file turns it
  into `STATUS_END_OF_FILE`; next-fit tokens (`BRIDGE_HANDLE_MAX` 65536) keep that token unused longer.
- **Kernel** (`kernel_bridge.c`): timers already signalled inside the lock before the DPC, reset inside it and logged when
  full here (NFSU1's autosave fix); only the count goes 128 -> 256. `kdisp_is_guest` drops a stale shadow whose memory now
  holds a guest event or semaphore; `KeInitializeEvent/Mutant/Semaphore` insert the shadow after writing the header.
- **Heap**: a request larger than the heap is refused; the top check is 64-bit.
- **Pad hotplug abort** (CoS `e64d110`): the CoS release check aborted in `SDL_NumJoysticks` ("pointer being freed was not
  allocated") as a controller disconnected: `xbox_InputGetState` -> `xbox_InputInit` on the game's thread rescanned pads
  while the main thread refreshed sdl2-compat's unlocked pad list for the hotplug event. `xbox_input_rescan()` now opens and
  closes pads on the main thread (in the 0.1.x host `apple_main.c`, now `mac_main.c`; at start and on `SDL_JOYDEVICEADDED/REMOVED`); the game's thread reads them
  under `g_pad_lock` without `SDL_GameControllerUpdate`; rumble takes the lock. Stress: `NFSU2_PAD_HOTPLUG_TEST=<ms>`.
  Rule: only the thread that pumps SDL's events opens, closes or enumerates pads. Checked: `tools/smoke.sh` OK; 120 s with
  `NFSU2_PAD_HOTPLUG_TEST=37` (about 3,600 pad rescans logged) exits by the timer, no abort.
- **Not ported:** CoS's factory game region (0x104), spawner guard, entity diagnostics and `HPCOS_*` switches.
- Verified: `tools/relift.sh` -> `stubcheck: 36 stubs, 0 real code`, build OK; `tools/smoke.sh` OK (75 s); a scripted Quick
  Race (START every 2.5 s, A every 2.5 s from 21 s, 100 s, throwaway HOME) exits by the timer in the race, no `[ICALL]`
  failure logged.

## 3e. Backports from the Prisoner of Azkaban port (2026-11-24, 0.1.3)

1. **Disasm `_prune_data_call_targets`** (hppoa `7b59edc`). This tree had none of it, so the whole pass came over: `_split_call_targets`
   recorded in `_pass_call_targets`, the prune and rebuild after the first `_build_functions`, and the chain rule (calls from a
   function that is itself only called from data are not evidence). Relift: 13,009 functions before and after, no start dropped or
   added, nothing printed by the prune; the 4 unit tests and the other 25 disasm tests pass.
2. **`XC_FACTORY_AV_REGION` (0x103)** (hppoa `c053b83`) answers NTSC-M `0x00400100`. This port has no region choice: the kernel
   hardcodes North America (DVD region 1, language English), and the XBE certificate region is 0x1. The index is not queried in a
   60 s run (no `index=0x103` in the log), so nothing changes here.
3. **`tools/stubcheck.py`** (hppoa `79c7af5`): it already covered `.text` plus D3D/XGRPH/DSOUND/XPP; now a stub past a section's raw
   size is `data`, not `code`. Result unchanged: 36 stubs, 0 real code, no new seeds.
4. Build OK; `tools/smoke.sh 60`: OK, 5 frames, last mean 17 (before the backports: not rerun; same gate).

5. **Metal shaders as MSL 3.0** (hppoa `b85ffa1`): `s_copts.languageVersion`, `RECOMP_MTL_LANG`, the hitch line counts pipelines.
   hppoa measured one combiner shader at 540 ms (4.1, the default) against 43 ms (3.0). Here, `tools/smoke.sh 90` A/B with
   `RECOMP_MTL_LANG=0` (log: `shader language 4.0`) against the default (`3.0`): both OK, 8 frames, last mean 16/17, no `shader failed`.
   The smoke route does not show the stall clearly: with 3.0 the only compile hitches are 4 programs 104 ms + 12 pipelines 44 ms and
   9 programs 157 ms + 19 pipelines 54 ms (about 25 ms a program); the default-language run had none above 50 ms in the same route
   (the route is not frame-exact, so those programs may not have been drawn). Needs a play test with a fresh HOME to compare.
6. **`tools/immscan.py`** (from hppoa, with `seedcheck.py` and `sigmatch.py`): 2,032 immediates point at code, 331 after `int3`/`ret`
   padding that are no function start (112 inside a lifted span, 219 free), all in `0x1BDE20..0x1C4B7B`. Every one is the same
   thing: `mov eax, <unwind table>; jmp 0x1B2442` (the C++ `__CxxFrameHandler` thunk, a few with a catch body after it), pushed by a
   function's SEH prolog (`push handler; mov eax, fs:[0]; push eax`, 258 hits, or `push handler; push eax; mov fs:[0], esp`, 73). They
   run only when an exception is raised and the game raises none (no handler ever entered in the logs), so they are real code that is
   never called: **none seeded**. No relift needed; stubcheck unchanged (36 stubs, 0 real code).
7. **Learned stick range** (hppoa `8cfb709`): not applicable. This port has no `RECOMP_STICK_RANGE` and no `stick_deadzone.h`;
   steering is unchanged.

8. **NV2A executor: inline/SET_VERTEX batches transformed** (hppoa `006d8a3`, only `nv2a_pb_exec.c`; the Metal draw-log aid and
   overlay capture were left out): `batch_is_ffp` no longer excludes inline batches (`RECOMP_INLINE_FF=0` = old rule),
   `SET_VERTEX_DATA4F(3)` sets the immediate diffuse, `prim_min_vertices()` keeps 1-vertex points and 2-vertex lines.
   **Proof it is safe here:** a temporary probe (not committed) logged every batch that the new rule or the 1/2-vertex rule would
   change, over a scripted Quick Race (title, menus, loading, race start, in-race, pause, 160 s, `RECOMP_GL_DUMP` every 300
   frames): **0 inline fixed-function batches, 0 batches of fewer than 3 vertices, 0 `SET_VERTEX_DATA4F(3)`**. NFSU1 draws its
   2D and HUD from arrays or vertex programs, so the three rules never fire and rendering cannot change. Screenshots of the same
   route on the new binary, normal and `RECOMP_INLINE_FF=0`, twice (4 runs), were also compared: menus, HUD, race start, in-race
   and pause look the same (HUD layout, text, speedo, minimap in place, no moved 2D); the pixel differences are timing (the route
   is wall-clock driven: movie frame, menu slide-in, loading bar, timer digits, opponent and pedestrian positions), and which
   variant ran first changed fps and the hitch count (292 vs 35, then 41 vs 189), so those are machine noise, not the rule.

9. **Metal fixes from PoA, round 4** (hppoa `b010ad5`, `918dac2`):
   - **P8 hash** taken (`bytes_hash_all` in `tex_get`). Route with `RECOMP_TEX_CHANGES=1`: P8 (format 0B) textures exist, two 512x512,
     seen to change once (frame 2345, loading); no visible difference.
   - **Polygon offset slope x render scale** taken (`apply_dynamic` gets the target scale; `RECOMP_MTL_ZSLOPE=0` off). The route (menus,
     loading, race, pause) never logs `polygon offset in use`, so the game does not use the offset there and nothing changes; routes
     with `RECOMP_MTL_ZSLOPE` on and off are the same code path.
   - **Reflection/normal/sphere texgen: not ported.** This `nv2a_metal` has no texgen (no `u_tg`, `u_mv`, `u_tp`, no eye-linear
     planes), so the PoA change, a small addition to PoA's existing texgen, has nothing to attach to. No `texgen ... not generated`
     warning occurs in the route. Porting needs the whole fixed-function texgen first; do it only if a car or reflection looks wrong.
   - `skin_second_layer` (`RECOMP_SKIN_LAYER`) left out as asked. Build OK, `tools/smoke.sh 60` OK.

10. **Round 5 renderer fixes from PoA (xemu audit, hppoa 0961689).** Each has an off switch. Depth clamp per pixel
    (`RECOMP_MTL_ZCLAMP_PIXEL=0` = old per-vertex clamp; `VsU.u_zv`). Clip-range pixel cull in CULL mode (`RECOMP_MTL_ZCULL=0`;
    new `vZw` varying, `Nv2aMslFs.zcull`; this port has no W-buffer, so no skip is needed). Stencil op 0 = ZERO
    (`RECOMP_MTL_STENCIL_ZERO=0`). Alpha test on rounded 8-bit alpha (`RECOMP_ATEST_ROUND=0`). FF lighting no longer
    flips normals facing away (`RECOMP_FF_FLIP_NORMALS=1` brings the flip back). The patch was hand-merged (this
    renderer is older: no `u_fog`, no W-buffer). The draw-log aids ([dl] clip/stencil, [zc]) were left out.
    Route A/B (160 s Quick Race, all five off vs on): static scenery identical, no new artifact; timing differs by
    wall-clock pad script only.

## 3f. Game facts kept from the removed upstream notes (2026-12-14)

The upstream agent notes (`engine/docs/NFSU1_SW_AGENT_NOTES.md`) were deleted: they were upstream prose. What the port still needs
from them, as facts:

- **XDK build.** This game's XDK (5558) has the same D3D, DirectSound and CRT code as NFSU2's (5849) apart from relocations, but its game
  code differs, so NFSU2's game-side patches do not carry over. D3D/audio functions the hooks wrap here: fence wait `0x1D0340`
  (device pointer `0x1DE9E8`), vblank handler `0x1D9BB0`, PGRAPH handler `0x1DA120`, flip queue `0x1D9EB0`, DSP command post `0x1E4CA1`,
  AC'97 channel reset `0x1EA5B2`, DirectSound lock `0x1E28B0`, CRT memmove `0x1B3640`.
- **Missed functions** the runtime needed as seeds: `0x781F0` (without it the car load crashed), `0x1EBC9C`, `0x1EC4DA`, `0x1F0717`,
  `0x1EFCB2` (USB/XPP). `config/seed_functions.json` holds them.
- **Lifter fixes, both in `engine/xboxrecomp/tools/disasm/functions.py`:** a conditional-jump target is never taken as the start of a gap
  function (an Options handler lost its epilogue, so the EA Trax select left `esi` wrong); and immediates read inside D3D are not function
  references (D3D writes pushbuffer words as immediates, which split a function and lost its switch bounds). `-DRECOMP_ABI_CHECK` finds
  this class of bug quickly (`[ABI] sub_X ...`).
- **Race teardown node** (`0x11BC20`): once a model-binding node held the allocator's `0xAA` fill as its link and the unlink wrote through
  it. The hook clears such a node and logs `[node]`.
- Without the D3D wrappers the boot stalls in the vblank handler at `0x1D9C2D` (`in al, dx`).
- Movies are EA `.mad` files; the lifted decoder plays them.

## 3g. Removed dead code (2026-12-14)

The Mac build is `-DNFSU2_METAL=ON` only. Deleted, 25,961 lines in all (`git diff --shortstat 47ec253..`):

| What | Lines | Proof it was dead |
|---|---:|---|
| `engine/xboxrecomp/src/nv2a_vk/` (Vulkan) | 4,745 | `XBOXRECOMP_VULKAN` was OFF, the `add_subdirectory` never ran |
| `src/nv2a_gl/` except `gl_vsh.c/.h`, `gl_psh.c/.h` | 2,938 | not built with Metal; the kept four are compiled into `libxbox_nv2a_metal.a` (MSL wrapper) |
| `src/d3d/` except `d3d8_null.c`, `d3d8_xbox.h`, `d3d8_swizzle.h`; `tests/d3d8_smoke/` | 10,788 + 1,112 | Windows D3D11 / POSIX GL paths; `XBOXRECOMP_D3D8_NULL` was ON, only `d3d8_null.c` was built |
| `src/nv2a/` except `qemu_shim.h` | 4,812 | `libxbox_nv2a.a` was built but the linker pulled no member of it |
| `src/video/` (Media Foundation player, GDI window) | 1,325 | replaced by `video_stub.c` (13 lines), see below |
| `engine/cmake/apple_ffmpeg.cmake`, the `NFSU2_FFMPEG_DIR` block | 35 + 16 | the build never set `NFSU2_FFMPEG_DIR`; `src/movie_vp6.c` is not in the tree |
| `NFSU2_VULKAN`, `XBOXRECOMP_VULKAN`, `XBOXRECOMP_USE_GL`, `XBOXRECOMP_D3D8_NULL` and `APPLE_HOST_GL` branches | n/a | in `engine/CMakeLists.txt`, `xboxrecomp/CMakeLists.txt`, the old host file, `nfsu1_main.c`, `nfsu1_game.h`, `nfsu1_options_game.c`; `nv2a_gl_install()` and `NFSU2_RENDERER=vulkan` went with them. Configuring without Metal is now an error |

Proof, before deleting: a linker map of `nfsu2_recomp` (`-Wl,-map`) listed from the xboxrecomp archives only `kernel`, `usb`,
`input`, `apu`, `devbus`, `platform`, `nv2a_metal` (with `gl_vsh.c.o`, `gl_psh.c.o`) and two members of `libxbox_video.a`
(`video_pump.c.o`, `fb_present.c.o`): no member of `libxbox_nv2a.a`, `libxbox_d3d8.a`, or any GL or Vulkan library.
`grep` for every file name and exported symbol outside the deleted folders found the uses below. After each group: a clean
`tools/build_release.sh` and `ctest` (10 of 10).

Kept, with the live use:
- `src/video/`: its POSIX stubs `xbox_VideoPlayFile`, `xbox_VideoIsPlaying`, `xbox_FramebufferWindowSet/Start/Present/KeyDown`
  are called by `kernel_bridge.c`, `nv2a_pb_exec.c`, `usb_gamepad.c` and `xinput_device.c`. Now `video_stub.c`.
- `src/d3d/d3d8_swizzle.h`: `#include`d by `kernel/nv2a_pb_exec.c` (texture unswizzling). `d3d8_xbox.h`: the umbrella header
  `xbox/xboxrecomp.h` (included by `nfsu1_host.c`, `nfsu1_main.c`). `d3d8_null.c`: the `xbox_d3d8` library.
- `src/nv2a/qemu_shim.h`: included by `apu_shim.h`; the umbrella header drops `nv2a_state.h` and `nv2a_regs.h` (nothing used them).
  `xbox_apu` now exports that include folder.
- `nv2a_gl/gl_vsh.*`, `gl_psh.*`: the Metal library's shader generators. Their `nv2a_gl_*` names stay.
- `nv2a_vk_*` variables: defined (weak) in `nv2a_metal.m`, set by `nfsu1_options_game.c`. Untouched.
- `engine/docs/NFSU1_SW_AGENT_NOTES.md` was already gone.
Notices: `LICENSES/NOTICE-xboxrecomp.txt` and `engine/xboxrecomp/NOTICE` drop `nv2a_regs.h` and `d3d8_combiners.h`, add `qemu_shim.h`;
the xemu (LGPL) credit stays for the APU. `tools/kit.py` and `tests/dmg_scan.py` named none of the deleted files; the kit's
link line loses `libxbox_nv2a.a` by itself. Untouched on purpose (another branch): `nv2a_metal.m`, `nv2a_post.m`,
`nv2a_metal_msl.*`, `kernel_bridge.c`, `usb_gamepad.c`, `nv2a_pb_exec.c`.
Verified 2026-12-14: clean release build, ctest 10/10, `tools/smoke.sh` OK (75 s, throwaway HOME), `tools/kit.py` runs on the new
build. Not run: `tests/dmg_no_game_code.sh` (needs a DMG from `tools/make_dmg.sh`).

## 3h. Installer feedback during long steps (2026-12-15, 0.2.0)

Owner's test of the 0.2.0 installer: during "Translate the game code to C" the window showed only "working…" and the overall
bar stayed at 11 % for minutes, and "Show details" opened an empty box.

- Cause (script): `build_game.sh translate` printed one `PROGRESS 5` and sent the lifter's output (via `regen.sh`) to
  `lift.log`; no `LOG` line at all. The lifter's own counter (`[i/N] Translating`) exists only with `-v`. Cause (app): the
  step row showed the fixed text "working…" (no elapsed time, no step bar), and the details list took only `LOG` lines.
- Fix (script): `translate` now runs the five lifter tools itself in `regen.sh`'s order and arguments (keep in step with
  `engine/tools/regen.sh`; the engine is untouched), with `-v` on disasm and recomp, in the background; every 2 s it prints
  a `PROGRESS` (phase, "functions N of total", "C files written N of total") and the new tool lines as `LOG`. `compile`
  prints a `LOG` line at every 10 % and at the link. Tests: `tests/test_build_game.py`.
- Fix (app, the kit's): step bar and ticking elapsed time, details list with step starts/ends and `LOG`, also after Done or
  Failed; headless mode prints `progress:` and `log:` lines. 111 Swift tests (kit and port).
- Measured 2026-12-15 (M1 Pro class machine, 8 jobs, shared with other agents' builds, so rough): translate 120 s (disasm
  and friends 36 s, recomp loads data silently 36 s, translates 13016 functions 40 s, writes 53 files), compile 12 s
  (55 files), the whole headless install 135 s. Not verified: how the window looks (no screenshot; the model tests cover
  the state), and a run on a slower Mac.

## 4. A self-contained repository and the installer

As for NFSU2: the patched tree is `engine/` (`git archive`), `tools/fetch.sh` is gone, `engine/gen/` is ignored. The patches
were kept in `docs/upstream-patches/` as the record until 2026-12-14; that folder is removed (the code it described is
rewritten), and this file is the record of how `engine/` was made.
nfsu1-sw's `CLAUDE.md` is `engine/docs/NFSU1_SW_AGENT_NOTES.md`.

**Replaced in 0.2.0** by the porting kit's installer (see "Migration to kit principles"); the text below is the 0.1.x state. The release kit was the NFSU2 port's, renamed (app `NFS Underground.app`, executable `nfsu1`, folder
`~/Library/Application Support/NFS Underground`, installer variables `NFSU1_*`), with three NFSU1 changes: the disc check above
(the import and the installer's "already installed" test), regen's `NFSU1_XBE`/`NFSU1_GEN_DIR`, and the DMG test's disc names
(`*.BUN`, `*.mad`, `*.abk`, `TRACKS`, `FRONTEND`). SDL is the same pinned build for macOS 15.

## Verification

The 0.1.x checks (the installer here is the old bash one; the 0.2.0 checks are in the sections below).

- `tools/smoke.sh`: 75 s, the menu opened and closed, the last frame not black: OK.
- Scripted menu shots (`NFSU1_OVERLAY_SCRIPT` + `NFSU1_OVERLAY_SHOT`): every page.
- Scripted Quick Race at 4x with bloom, in a window: 54-60 fps on the M1 Pro, the picture correct.
- `tools/make_dmg.sh`: DMG 5.2 MB, `tests/dmg_no_game_code.sh` PASS (361 disc files, 64 windows of 2.3 MB of code).
- A headless install from the DMG into a clean HOME (`NFSU1_NO_UI=1 NFSU1_IMPORT_ISO=… NFSU1_INSTALL_DIR=…`): copy 1.8 GB +
  check + lift + compile + link + icon = **2 min 17 s** on the M1 Pro; the installed app started from its player folder
  (`game/` with the saves in `UDATA/`, `player/`, `saves/`, `cache/`, `logs/nfsu1.log`), found the controller and ran 60 s.
- `tools/publish_check.sh`: PASS.

## Pitfalls (each cost a run)

- **The disc's `default.xbe` hash:** see 1.
- **`regen.sh` isn't executable** in nfsu1-sw: run it with `bash`.
- **A binary file in a diff:** `git apply` aborts the whole patch on a binary hunk without a full index; `git diff --binary`.
- **zsh doesn't split `$VAR` into words** (again): `perl -pi … $F` got one file name with spaces. Run such loops with `bash -c`.
- **A patch with Dear ImGui is 3.6 MB:** the publish check's 2 MB limit; the record leaves `third_party/` out.
- **Renaming `NFSU2_` to `NFSU1_` by pattern** also renamed CMake's `-DNFSU2_GEN_DIR` in `build_release.sh`: the engine keeps
  `NFSU2_*` names (nfsu1-sw's shared glue), only regen's and the installer's are `NFSU1_*`.

## 5. Overlay audit (2026-11-28)

Every row the menu showed (15), on the dev build (M1 Pro, 4x), in a throwaway HOME, after the same audit in the NFSU2
port (its `docs/PORTING.md` §16). `RECOMP_PAD_SCRIPT`: START x8, A every 2.5 s from 21 s to 65 s (Quick Race, Olympic
Square, Golf GTI), START at 80 s pauses the race (the paused frame is static). Rows changed live by
`NFSU1_OVERLAY_SCRIPT`; `RECOMP_GL_DUMP` every 30 frames, matched to each state by file time; PSNR against the paused
baseline (noise floor 48-49 dB: the pause menu's highlight). Restart rows through `settings.ini`.

| Row | How verified | Evidence | Verdict |
|---|---|---|---|
| Display | same host code as NFSU2 (the 0.1.x host and menu, both replaced since), proven there | Full Screen: `window over the whole panel` | works |
| Resolution Scale | live 4x -> 2.5x -> 4x | `[options] resolution scale 250%`, back to 400% | works |
| Picture | settings.ini `screen=fit` vs `crop`, 1440x900 window (16:10) | Fit: the top 60 rows black (mean 0.0); Fill: picture there (mean 19.5) | works |
| Frame Rate | settings.ini `fps=30` vs 60 | 30: menus 51-55 fps, race 30.0; 60: race 59.7-60.0 | works (replaced on 2026-12-15 by the step lock and the 60 fps Tweak: "Game clock") |
| Anti-Aliasing | live On -> Off -> On | FXAA frames (`_fxaa` dumps) only while On; plain frames identical (inf) | works |
| Anisotropic Filtering | live 16x -> Off -> 16x | 37.0 dB | works |
| Square Pixels | live | game frame 3413x1920 -> 2560x1920 -> 3413x1920 | works |
| Car Reflections | live Off, On | 34.4 dB | works |
| Gamma | live Original -> Modern -> Warm (menu shots, outside the panel) | luma 12.1 -> 14.5 -> 10.5 | works |
| Effects | live Bloom + AO, Off | 35.3 dB, 32.8 dB; back to Bloom 53 dB | works |
| Motion Blur | code + a temporary probe (not committed) on every 160-512 px surface a draw sampled, front end and 55 s of Quick Race with `NFSU2_BLUR_OFF=0` | the row skips draws that sample NFSU2's blur ring (`02EBA380`/`02F05400`); NFSU1 never samples those (its 320x240 surfaces are `02D87F80`, `02E1E080`, `02DD3000`, `02F98380`, each only into 320x240) | can't work: **hidden** |
| Master Volume | live 50 % -> 100 % with `RECOMP_AUDIO_DUMP` | RMS per second 410-530 -> 1100-1980 | works |
| Keyboard as Controller | settings.ini `keyboard=0` vs default | `[keyboard] on: ...` only with the default | works to SDL |
| Performance Overlay | live On | counter top left in the menu shot | works |
| Logs | live in the installed app (clean install, throwaway HOME) | Finder opened `<player folder>/logs/` | works |

Found: Motion Blur could not do anything in NFSU1 (NFSU2's surface addresses): removed from `nfsu1_options.c` and the
README; an old `blur=` line in `settings.ini` is ignored.

Widescreen check (from the HP Xbox audit, where `RECOMP_WIDESCREEN=1` stretched 4:3 games): a race frame with the
default `RECOMP_WIDESCREEN=1` against `=0`, both shown 16:9. With 1 the game draws real 16:9 (round gauges and minimap,
the car in proportion, more scene at the sides; with Square Pixels the frame is 3413x1920); with 0 it draws 4:3
(2560x1920) and the picture is stretched (oval gauges, a wide car). The default stays 1.

Release 0.1.4 checks (2026-11-28): `tools/make_dmg.sh` (DMG 5.0 MB, `dmg_no_game_code: PASS`, 361 disc files, 64 code
windows); headless clean install from the mounted DMG with the ISO into a throwaway HOME: 129 s with the final DMG (164 s for the first build), app 18 MB; the
installed app: 60 s smoke (clean exit), the Graphics page without Motion Blur, menu Logs opened its folder;
`tools/publish_check.sh`: PASS.

## Settings overlay of the porting kit (2026-12-14)

The old Dear ImGui widget menu (`overlay.mm`, `nfsu1_options.c`, `engine/third_party/`) is replaced by the kit's overlay
in `overlay/` (Metal, SDL2; Dear ImGui 1.92.9 and Roboto, one copy) and this port's table
`engine/src/overlay/nfsu1_options.cpp`. Sections: Graphics, Sound, Controls, Other; since 2026-12-15 also Tweaks (60 fps,
"Game clock" below).
Test hooks are `NFSU1_OVERLAY_SCRIPT`, `NFSU1_OVERLAY_PAD`, `NFSU1_OVERLAY_SHOT`; the folder variable is `NFSU1_PLAYER_DIR`.
`settings.ini` keys are now the environment names (old key -> new key):

| Old | New | Values |
|---|---|---|
| `fullscreen` | `NFSU2_FULLSCREEN` | 0, 1 (same) |
| `screen` | `NFSU2_SCREEN` | fit, crop (same) |
| `fps` | `NFSU2_FPS_CAP` | 60, 30 (same); since 2026-12-15 both are dropped on update ("Game clock") |
| `gamma` | `NFSU2_GAMMA` | original, modern, warm (same) |
| `effects` | `NFSU2_EFFECTS` | bloom, ssao, off (same) |
| `volume` | `NFSU2_VOLUME` | 0 to 100 in tens (same) |
| `keyboard` | `NFSU2_KEYBOARD` | 1, 2, 0 (same) |
| `fps_counter` | `NFSU2_FPS_COUNTER` | 0, 1 (same) |

The old file lived in the working directory (`player/`); the overlay reads `<player folder>/player/settings.ini`, which is
the same place for the installed app. Exit Game, the window's close button and the smoke timer all end in one function
(`host_quit` in `mac_main.c` since the own Mac host; `quit_app` in the old host before): log `[apple] quit`, save
`settings.ini`, `xa2_pause(1)`, wait for the game's file writes, wait up to 500 ms for the committed Metal frames
(`nv2a_mtl_wait_gpu`), `_exit(0)`. No row posts a game job, so `overlay_drain_game_jobs()` is not wired.
Game-owned rows (`nfsu1_option_set`) still run on the render thread, as before.
Verified in the running game (throwaway HOME, 2026-12-14): every row changed by script (log line per change: `[overlay] <row> = <value>`,
`[MTL] rendering at 1x`, `[post] gamma modern`, `[post] ... ambient occlusion on`, window resize for Display mode, FPS counter in the
shot), Exit Game -> confirm -> `[apple] quit (Exit Game)` with exit 0, `tools/smoke.sh` OK, ctest (overlay tests and
`nfsu1_table_test`) and `overlay/tests/compile_check.sh` pass. The controls list wording is not yet checked against the game's own controls screen.

## Own picture effects (2026-12-14)

The Metal picture effects and renderer parts that came with patch 0007 from NFSU2Deadware (MIT) were removed and written
again from a behaviour description (formulas, constants, value ranges, env names, log formats, order of passes) and the public
FXAA 3.11 description. The first writer saw the marked borrowed blocks while compiling the tree, and an independent review
(2026-12-14) found borrowed code still in the result. Those blocks are now excised (stubs, see below) and are being rewritten from
fact sheets by a writer who has not seen them. Code (MIT, ours) so far:

- `engine/xboxrecomp/src/nv2a_metal/nv2a_post.m` (+ `nv2a_post.h`): gamma Original/Modern/Warm, FXAA 3.11 quality path,
  bloom (bright pass, 4-pass 9-tap blur), ambient occlusion (12-sample spiral, depth-aware 4x4 blur) with the scene detection
  (150/60-draw hysteresis) and the 20-frame fade-in, composite, render scale (Options/env/native), square pixels, per-surface
  scale (offscreen scale, 320x240 blur ring), the 16:10 crop decision, the present modes and the vblank phase lock, and the
  "effects off on a shader failure" path.
- `nv2a_frametime.c`: the `[ftime]` / `[present]` histograms (0.1 ms bins).
- `nv2a_metal.m`: polygon offset (`RECOMP_MTL_ZBIAS`, `RECOMP_MTL_ZSLOPE`), invariant positions (`RECOMP_MTL_INVARIANT`).
- `nv2a_metal_msl.c`: the per-axis vertex grid snap (1/16 pixel, pull to a stored pixel edge only for vertices on the 1/32 grid).
- `kernel_bridge.c`: vblank period (16667 us; 16683 with `NFSU2_PRESENT=free`; halved by `RECOMP_VBLANK_HZ=120`;
  `RECOMP_VBLANK_US` 4000..40000) and the exact final sleep (1500 us margin).

Off until rewritten (stubs, `TODO(rewrite)` in the code, facts in the fact sheet's section 15): the early cube-face refresh
(`RECOMP_MTL_CUBE_EARLY`; the bind-time copy still keeps the reflections right), mip chains (textures have one level, DXT only
level 0) and anisotropic filtering, the Fill crop copy (Fill shows the letterboxed picture), the FPS counter, the `_fxaa` dump,
`RECOMP_GL_DUMP_AT`, `RECOMP_SURF_LOG`, the phase-error figures of the `[present]` line (0.00) and the y offset of the vertex grid
snap (it uses the x offset).

Switches: every effect is off on its own (`NFSU2_GAMMA=original`, `nv2a_vk_fxaa` 0 or `RECOMP_VK_FXAA=0`, Effects Off =
`NFSU2_BLOOM=0 NFSU2_AO=0`). With all three off the present is the plain copy, and no effect pass, copy or work texture is
made. All effect pipelines are built at renderer start.

Changes on purpose: a post shader or pipeline that fails to compile turns the effects off (`[MTL] post shaders: ...`,
`[MTL] post pipeline <name>: ...`) instead of stopping the renderer. (Mip chains and anisotropy are off until rewritten.)

Evidence (2026-12-14, M1 Pro, 3456x2234 window, 400 %, baseline binary `baseline2`). Moving frames differ between any two runs
(the game paces on real time), so only static frames, logs and the offline harness are compared.

| Part | Method | Result |
|---|---|---|
| Gamma Modern/Warm, FXAA (+gamma Original/Modern/Warm) | `tests/post/run.sh` on dumps f00300 and f00900 (2048 x 1024 window), real Metal passes against plain C | 0 pixels over 1 LSB, max difference 0 |
| Bloom, AO, AO + bloom, AO debug, bloom 1.0 | same harness, synthetic depth (ramp, box, sky) | 0 pixels over 1 LSB (max 1 LSB in AO debug) |
| Old shaders against the new ones | `tests/post/run.sh` writes the removed shader source (commit `ab5cb17`) to a scratch file and runs both on the same dump, depth and settings | present: Modern/Warm identical, FXAA max 1 LSB; scene (AO, bloom, both, debug): max 1 LSB, 0 pixels over 1 LSB (2026-12-14, after the excision) |
| Shader failure | harness: a library that does not compile | effects off, forced FXAA still leaves the plain copy, a flip with nothing built is safe |
| Static in-game frames | route (scripted Quick Race, 95 s), new vs baseline run 1 (baseline r1 = r2 for these frames) | f00900 and f00900_fxaa identical in 2 of 2 runs; f01200 identical and f01200_fxaa max 1 LSB (2 channels) in run 2; run 1 reached the title prompt earlier (boot timing), as baseline r2 does at f00300/f00600 |
| Scene detection | `[post] scene effects ran in N of the last 600 frames` | new 0/0/440/216/420/600/600/600, baseline 0/0/434/224/403/600/600/600 (run-to-run spread of the same size) |
| Render scale, square pixels, offscreen scale, blur ring | `RECOMP_SURF_LOG=1` lists, 50 s route, new vs baseline: default (4x, square on), `NFSU2_SQUARE=0`, `RECOMP_GL_SCALE=2`, `NFSU2_OFFSCREEN_SCALE=0.5`, `NFSU2_BLUR_SCALE=1.5` | identical lists (13 surfaces each, e.g. 640x480 -> 3413x1920 / 2560x1920 / 1707x960, 320x240 -> 853x480 / 640x360, 128x128 -> 171x128 / 85x64); harness size table passes |
| 16:10 crop, FPS counter | `NFSU2_SCREEN=crop NFSU2_FPS_COUNTER=1`, overlay drawable shots in a race | measured before the excision, both worked; both are off until rewritten |
| Log lines | smoke and route logs | `[post] gamma ...`, `rendering at 4x (Options -> Video), surfaces up to 16384`, `invariant positions on`, `[metal] drawable 3456x2234 (1.547)` as in the baseline |
| Gates | `tools/build_release.sh`, CTest (8/8), `tools/smoke.sh` | pass |
| Pacing, `[ftime]` p99, flip rate, dumps in 95 s | deferred: timing runs on a quiet machine, per ladder stage | **not yet measured** |

Not proven: the polygon offset (the route logs no `polygon offset in use`; NFSU1's route does not use it), DXT mip chains on
distance textures in a moving frame, `RECOMP_VBLANK_HZ=120`, the phase lock's effect, AO on a real depth buffer against the
baseline (harness uses synthetic depth).

Update (own Metal renderer, below): the stubs above are written; the diagnostics are rewritten, `NFSU2_TEXFLIP` and the
motion-blur skip are gone, and the after-vblank DPC hook (no definition in NFSU1) is removed. None of NFSU2Deadware's code is
left in the engine (see below); its credit row and license file are removed.

## Own Metal renderer (2026-12-14)

### What happened, honestly

1. The Metal renderer core, its NV2A shader generators and the present helpers (`nv2a_metal.m`, `nv2a_metal_msl.*`,
   `nv2a_gl/gl_vsh.*`, `gl_psh.*`, `apple_present.h`; from nfsu2-ios and NFSU2Deadware) were removed (`1c0b317`) and a first
   writer built a new renderer (`nv2a_metal/mtl_*`) from two fact sheets. That writer's tree still held the old code as
   patches (`docs/upstream-patches/`), and a review found two problems: its shader translator (`mtl_shadergen.c`) was in effect
   a translation of the old generators, and identifiers of the old code had leaked into the rest (about 25 in the first
   review, 60 distinct names in the gate's baseline).
2. The translator was deleted and written again (`mtl_translate.c/.h`) by a second writer from the fact sheet's shader
   semantics only, tests first. The same writer renamed every flagged identifier and rewrote the blocks around them in its own
   structure (surface lookup, texture cache, staging memory, passes and blits, stage binding, blend and stencil mapping, the
   feedback copy, vertex upload), and rewrote the program/pipeline module and the cache file. The second writer never saw the
   old code: not the patches, not git history before the review, not the other repositories.
3. A gate script compares the identifiers in `engine/xboxrecomp/src/nv2a_metal` with a list taken from the old code (kept
   outside the repository); it now reports 0 hits.
4. `docs/upstream-patches/` is removed. With the effects (written earlier) and this renderer, none of NFSU2Deadware's code is
   left, so their license file and credit row are gone (they are still thanked in the README for starting the Mac work).
   nfsu2-ios stayed credited for the Apple host until it was replaced too ("Own Mac host").

What this does not prove: a gate over identifiers cannot show that no structure was carried over by the first writer outside
the rewritten blocks; the second writer read the first writer's tree (as instructed), so its layout influenced the result.
The behaviour is meant to be the same as before (same fact sheets), so similar behaviour is expected, not a sign of copying.

### Files (all MIT, ours)

| File | What |
|---|---|
| `nv2a_metal/mtl_translate.c/.h` | NV2A vertex programs (MAC/ILU, `a0`, constant writes), the fixed-function and pre-transformed paths, the per-axis vertex snap, texture stage modes, register combiners and the final combiner, alpha test, clip-range cull, to MSL |
| `nv2a_metal/mtl_pipes.m/.h` | programs and pipelines: hash lookups, Metal's asynchronous compile, a bounded wait on a miss, parallel prewarm at start, records written from a serial writer queue |
| `nv2a_metal/mtl_cachefile.c/.h` | the record file (`NFSU1MTL` v3, checksummed records), `O_APPEND`, `flock` against a second process, a damaged tail cut off |
| `nv2a_metal/mtl_render.m`, `mtl_renderer.h` | the back end: targets and depth, passes, texture cache, samplers, state mapping, vertex staging, instancing, clears, flip, present, dumps, statistics |
| `nv2a_metal/mtl_util.c/.h` | plain C helpers: primitives, texture layout, unswizzle, hashes, rectangles, BMP |
| `nv2a_post.m` | the picture effects (written earlier); the FPS counter switch fix below |
| `kernel_file_activity.c/.h`, `kernel_file.c`, the host's main file (now `mac_main.c`) | quit waits for the game's file writes |

### Review findings fixed

- **No missing geometry on a cold cache.** A draw whose shader is new starts the compile and waits for it, within one budget
  of 200 ms per frame shared by all its draws (given back at the flip); after that, misses are skipped until the next frame.
  `RECOMP_MTL_COMPILE_WAIT=<ms>` sets the budget, `0` skips while compiling (the old behaviour). The start-up prewarm stays.
- **Quit keeps a save.** Guest files opened for writing are counted (create/open for write +1, close -1); create, truncate,
  set-information, write and the close of a writer stamp the activity time. Quit waits until 0.5 s were quiet, at most 5 s
  (`[apple] quit: waited N ms ...` / `TIMEOUT ...`); a writer handle left open without writes (a profile kept open
  read-write) does not hold it up. Test: `quit_wait` (a truncating create, then the wait; an idle open writer is quiet).
- **Instancing** is back, on by default (`  [MTL] instancing on`; `RECOMP_VK_INSTANCE=0` off, `2` every other frame): a
  vertex-program draw with every attribute fetched as stored is held; the next draw is added as an instance when no register
  outside the ignored set changed and the batch is identical; constants are contiguous, 192 per instance. A draw that
  samples its own render target is never held or appended.
- **Cache writer:** pending records are under a lock; only the writer queue touches the file after start; quit does a
  `dispatch_sync` on that queue.
- **Staging overflow:** spare buffers are made at start and refilled on a background queue, never on the render thread; a
  texture whose upload ran out of room keeps no hash and is uploaded again at its next use. See the staging rules below.
- **Cache file:** `O_APPEND`, exclusive `flock` (a second process reads, never writes); tests for a cut file, a bad checksum,
  an unknown record, another version and a foreign file (`mtl_cachefile`).
- **Depth-stencil states:** the table doubles when half full (no 512 limit).
- **Vertex program key:** recomputed when the start slot changes, not only on a new program generation.
- **Lost features:** `NFSU2_FPS_COUNTER=1` now turns the counter's switch on once, so Cmd+Option+F turns it off again; the
  `[hitch]` line shows program and pipeline time and the shader waits. Texture uploads and new-target clears always go into a
  separate upload command buffer committed before the frame's (documented in `mtl_render.m`; uploads happen at a texture's
  first use in a frame, so the picture is the same as uploading in place).

### Changes on purpose / risks

- **Staging.** Each frame stages vertices, indices, constants and texture data into a 32 MB arena. When it is full the frame
  continues in a spare buffer (made ahead of time off the render thread). When no spare is ready, the frame's work so far is
  committed, the CPU waits for the GPU, and the arena starts over: a hitch instead of a missing picture. Before a draw opens its
  pass it reserves an upper bound of its staging, so this flush never happens in the middle of a draw (the draw would lose
  memory it already uses). A held instanced draw reserves one constant set; an appended instance extends it in place only while
  those constants are still the last thing staged, otherwise the held draw is released and the new one starts its own.
  Counters: `[mtl] frame N: staging ring (32 MB) full: S spare buffers, F GPU flushes, D dropped` (first 20 frames that hit it)
  and the totals in the `RECOMP_DRAW_STATS=1` line. "Dropped" is left only for a request larger than a spare buffer. Risk: a
  flush is a stall on the render thread; a frame that needs it is slower, not wrong.
- **Shader waits.** The wait for a new shader is a per-frame budget (200 ms total), not per draw, so N new shaders cannot stall a
  frame for N x 200 ms. Risk: in a frame with many new shaders the later ones are skipped for that frame (counted as skipped in
  `[hitch]` and the stats line), as before this change for every new shader.
- **Quit.** A writer handle left open without writes no longer delays quit; a save that pauses more than 0.5 s between writes
  with its handle open could be cut (not seen; the game writes its save in one go).
- **Combiner state words** are stored in our own order; the record file went to version 3, so an older cache is rebuilt once.

### Evidence (2026-12-14, M1 Pro, shared machine: no timing claims)

Route: `scratch/nfsu-migrate/bin/route.sh` (scripted Quick Race, 95 s, throwaway HOME, so an empty shader cache), baselines
`b2_r1`/`b2_r2` (old build), old binary `new2_nfsu2_recomp` for the logs.

| Check | Result |
|---|---|
| Gate | `clean-room-gate.sh engine/xboxrecomp/src/nv2a_metal`: 0 hits, exit 0 |
| Build, CTest | `tools/build_release.sh` clean; CTest 15/15, incl. `mtl_translate` (189 GPU checks), `mtl_cachefile` (62), `mtl_util`, `quit_wait` |
| Smoke | `tools/smoke.sh` OK (75 s, last frame mean 17) |
| Static frames | f00900, f01200 bit-identical to both baselines; f02100, f02400 bit-identical to `b2_r1` (the baselines differ there by 44-53 dB); f01200_fxaa max 1 LSB on a handful of bytes; f00300/f00600 show the intro movie at another frame (boot timing; the two baselines also differ there) |
| Race frames | f02700 and later: same scene, the car stopped at another place (race clock 12.14 vs 10.81 s at f03600): the real-time pad script meets a different frame timing, because draws now wait for their shaders instead of being skipped. Picture checked by eye |
| `RECOMP_SURF_LOG` | 13 surfaces, list identical to the old binary's |
| Instancing (`RECOMP_DRAW_STATS=1`, in race) | new: 2507-2630 draws -> 1379-1498 calls, 1127-1132 instances appended per frame; old binary: 2576-2800 draws -> 1429-1650 calls, 1141-1150 appended |
| Cold cache | 95 s route with an empty cache: 0 draws skipped, 71 shader waits, the longest frame wait 152 ms |
| Cold vs warm dumps | first 600 frames at 1x, every frame: cold vs warm 432 differ, warm vs warm 408 differ, cold vs the second warm run 161: the boot movie's timing dominates, so no difference caused by the cache is visible |
| Prewarm | warm run: `prewarm: 25 programs (13 libraries compiled), 52 pipelines` |
| Second review round (staging, per-frame budget, quit, instancing condition) | CTest 15/15 (`quit_wait` with the idle open writer case), smoke OK, gate 0 hits. Two 95 s routes, empty cache, `RECOMP_DRAW_STATS=1`: 0 spare buffers, 0 GPU flushes, 0 dropped, no "staging ring full" line (the first round's run had one "full" line near frame 1375); 0 draws skipped; worst shader wait in a frame 100 ms (first run) and 1 ms (second); per frame in race 2478-2532 draws -> 1307-1363 calls, 1169-1170 instances appended. f01200 bit-identical to both baselines in both runs, f01200_fxaa 2 bytes off by 1. f00900 shows the intro movie in both runs (the baselines are on the fade after it) and the later menu frames are one menu step behind the baselines: the frame count meets the real-time movie and pad script at another point. Not explained; the pictures checked by eye are correct |

Not proven: the FPS counter toggle on screen (no key press in the scripted run), a save written at the moment of Exit Game in
the real game (only the unit test and a quit with no open writer), instancing's picture against non-instanced in a moving frame
(frames move between runs), the 16:10 crop and the counter on the drawable, the polygon offset (not on the route), and any
timing claim. Intermediate commits of this rewrite do not build on their own (the renderer commit completes them).

## Missing road and floor near the camera: clip-range cull depth (2026-12-15)

**Symptom** (owner's play test of 0.2.0): in races the road in front of and beside the car, and in the front end the garage
floor at the bottom of the main menu, Quick Race menu and car select, was missing in sharp-edged triangles. Through the
holes showed the clear colour (flat dark navy), a layer drawn before the road (the reflected scenery, so it looked like a
mirror) or nothing. 0.1.4 drew them.

**Cause.** The NV2A's clip-range cull (`SET_ZMIN_MAX_CONTROL` CULL mode) drops a pixel whose window depth lies outside
`[CLIP_MIN, CLIP_MAX]`. The window depth is linear in screen space: the rasteriser interpolates the per-vertex depth
`z/w` without perspective. The new translator passed `z/w` as an ordinary varying, which Metal interpolates
perspective-correctly, so each corner is weighted by `1/w`. On a large road or floor triangle whose near corners lie in
front of the near clip (window depth below `CLIP_MIN`, small `w`), those corners dominate the interpolated depth all the
way across the triangle, so pixels that are well inside the range were dropped. The whole lower part of the triangle pair
vanished, with straight edges.

**Fact used** (behaviour, not code; also read in the 0.1.4 renderer): the depth for the cull is the window depth of the
pixel, linear in screen space, so it must be interpolated as `z/w * w` and `w`, both perspective-correct, and divided per
pixel (or interpolated without perspective).

**Fix** (`mtl_translate.c`, ours): the vertex shader writes `zw = (window depth * w, w)`; both are linear in clip space, so
Metal's clipping and perspective-correct interpolation keep them right; the pixel shader tests `zw.x / zw.y` when
`zw.y > 0`. The rest of the cull (registers, `RECOMP_MTL_ZCULL=0` switch) is unchanged.

**How it was found.** The route's race frame f02280 showed the dark navy road at 640x480. Switching the suspects off one
at a time on the same route: the executor's off-screen cull (`RECOMP_CULL=0`) and the per-vertex depth clamp
(`RECOMP_MTL_ZCLAMP_PIXEL=0`) left the hole; the clip-range cull off (`RECOMP_MTL_ZCULL=0`) drew the road. The
translator test `mtl_translate` now draws a near/far strip (top `w` 100, depth 0.9; bottom `w` 0.5, depth -0.5; range
[0.05, 0.95]): rows 0 and 1 must draw, rows 2 and 3 must be culled; the old shader culled rows 0 and 1 as well. The test
harness now sets `MTLDepthClipModeClamp` like the renderer.

**Evidence** (2026-12-15, M1 Pro, shared machine; the scripted Quick Race route at 640x480, `RECOMP_GL_DUMP` every 30
frames; 0.2.0 = `d48004b`, 0.1.4 = `master` built from the same disc):

| Check | Result |
|---|---|
| Race start line (the car on the grid, race clock about 6 s) | 0.2.0: the road below the start line flat navy; fix and 0.1.4: asphalt. Bottom-left 220x80 pixels: mean 29.5 / 57.9 / 58.3, bluish pixels 58 % / 0 % / 0 % (0.2.0 / fix / 0.1.4) |
| Main menu, Quick Race menu, car select | the garage floor at the bottom is drawn again, as in 0.1.4 (by eye; the menu frames are a few steps apart between builds) |
| Suspects switched off on 0.2.0 | `RECOMP_CULL=0` and `RECOMP_MTL_ZCLAMP_PIXEL=0`: road still missing; `RECOMP_MTL_ZCULL=0`: road drawn |
| CTest | 23/23, `mtl_translate` 193 checks (4 new) |
| Smoke | `tools/smoke.sh` OK (75 s) |
| Determinism | step logs (`NFSU1_SEED=1234ABCD`, `NFSU1_PAD_STEPS=0:rt:2400`, 150 s) of 0.2.0 and the fix: the 2670 race steps both runs reached are identical in every field before `\|` except the wall-clock ones (`in=`, `clk=`, `c60=`) |

**Not verified:** the yellow rectangle on one loading screen (owner's shot, at 4x scale): not seen on the route's loading
screen nor in the 19-minute play recording, so it is not known whether this fix covers it. The fix was not run at the
owner's settings (full screen, 4x scale, anti-aliasing, 16x anisotropic filtering) or with a person playing.

## Detail distance: the game's model swaps moved out (2026-12-15)

**Seen** (owner's play test, recording at 60 fps, 16:10 full screen): far road, barriers, buildings and trees seemed to
"light up" or change between two frames, and a pickup in traffic changed its model as the player closed in.

**Cause:** not the renderer. Frame by frame, the changes are whole objects swapping model on one frame, which is the game's
own level of detail. It chooses a model by an object's size on a 640x480 screen, which was hard to see on a TV at 480 lines
and is easy to see at 2234:
- scenery: `sub_0004C0E0` (cdecl: view, centre, radius) returns that size (the view's projection scale / distance x radius,
  truncated); its only caller, the instance drawer `sub_0004C1B0`, takes the first of the object's four models whose
  threshold (signed words at model set +0x18, models at +0x24) the size reaches, else draws nothing;
- cars: `sub_001298F0` steps down from the car's finest allowed model while its size is under the .rdata table
  {120, 45, 20, 0} at 0x2047F4; at 0x204804 (18) the same size picks the cheaper path.
The same design as NFSU2 (its `sub_001C6900` / `sub_001C69C0`, car table 0x35EBA4); the functions do not match byte for byte,
they were found by their instruction shape.

**Fix:** Graphics > **Detail Distance** (`NFSU2_DETAIL_DISTANCE`: Original 1, 2, **4**, live). `nfsu1_hooks.c` wraps
`sub_0004C0E0` and multiplies the size it returns (`nfsu1_detail_size`; 0 and negatives, "not in view", stay), and divides
the five car values by the factor (checked against the original values first; if they differ the cars keep the original).
Nothing but the drawers reads either.

**Evidence:** `nfsu1_logic_test` (sizes, factors), `nfsu1_table_test` (row, default, live). Scripted Quick Race with the race
seeded, x1 against x4: all 1544 race steps identical in the step log; shots at the same race steps show the finer far cars,
lamps and billboards at x4. Heaviest setup (4x scale, Bloom + AO, 60 fps), one run each: same frame times and GPU time
(p50 about 9-10 ms, p99 under 16 ms, 0 missed vsyncs). Not measured: older Macs. The swaps still happen, four times farther.

## Every setting live; scale and detail up to 8x (2026-12-15)

**Asked** (owner, after play test 3): no setting should need a restart; more Resolution Scale and Detail Distance steps.

**Picture.** The shape was read once (`xbox_video_aspect`, from `RECOMP_ASPECT`), and 4:3 also turned the Xbox
widescreen flag off at boot. Test first: a race and the front end with the flag on and the shape at 4:3 against the old
4:3 (flag off): the frames are equal (difference 0 at race steps 300 and 600 and at front-end frames 200-1000) and the race
steps are equal. So the title draws the same picture either way, and the flag can stay on. Now `xbox_video_set_aspect`
(kernel) changes the shape while the game runs, from the host's `nfsu1_picture_set` (the Picture row's apply). Everything
that used the shape reads it each frame: Hor+ (`hor_plus`, `wide()`), the race HUD (`wide_hud`, `nfsu1_hud_shift`), the menu
un-squeeze, the present area, and the square-pixel surface size (`nv2a_post_scale_flip` rebuilds the surfaces when the shape
changes, as it does for the scale).

**60 fps.** The step mode was read once (`init`). The row now sets `nfsu1_fps60_want`; `adopt_mode` (before each step)
takes it only outside a race (`s_race_step < 0`) and restarts the lock's timing state, as at boot. A race never changes its
step half way. `NFSU1_STEP_LOCK` (test) still forces a mode. The frame-time target of the stats follows the mode.

**Evidence** (1728x1117 window, scripted Quick Race, seed 1234ABCD):
- switched in the front end: 16:9 -> 4:3 and 4:3 -> 16:9 give race shots equal to a run started with that shape (difference
  0) and equal race steps; 30 -> 60 fps gives the same 2055 race steps as a run started at 60 fps;
- switched mid-race: Picture changes at once (pause screen and, after resuming, the race display fit the new shape);
  60 fps does not change until the race ends;
- all steps before the menu opens are equal to a run without the switch.

**Scale up to 8x.** The renderer limited the scale to 4x (`nv2a_post_scale_start`, `nv2a_post_scale_flip`); now 8x.
Surfaces are limited by the GPU's texture size (16384 on Apple GPUs from A9 / M1): 8x is 5120x3840, about 6827 wide with
square pixels at 16:9. Race with AO and Detail 8x, full screen 3456x2234 on the M1 Pro:

| Scale | GPU p50 | GPU memory | Race |
|---|---|---|---|
| 1x | 6.0 ms | 375 MB | 30 fps |
| 4x | 9.7 ms | 517 MB | 30 fps (60 with the tweak) |
| 6x | 20.4 ms | 707 MB | 30 fps |
| 8x | 37.8 ms | 969 MB | 28 fps: the game runs about 8 % slower |

At 4x, 6x and 8x the first 700 race steps equal 1x. The `[gpu]` log line now gives the GPU memory in use. The Options >
Camera row of the game shows the same 10 steps (one value at a time); not looked at on screen.

**Detail Distance** adds 6x and 8x (`nfsu1_detail_factor`; the size clamp already allowed 8).

## Picture shape: drawn at 4:3, 16:9 or the screen's shape, never cut (2026-12-15)

**Seen** (owner's play test of 0.2.0, full screen on a 16:10 MacBook, Picture = Fill): the race display lost its edges
("Current:" -> "rrent:", the standings' names, the speedometer's MPH), the pause menu sat on the left edge, the front end's EA
logo was cut.

**Cause:** Fill did not draw a 16:10 picture; it zoomed the 16:9 one until it filled the height and cut the sides
(`nv2a_post_crop`). Hor+, the race HUD shift, the menu un-squeeze and square pixels were fixed at 16:9 (0.75, 4/3,
640/6 = 106.7), so the HUD stood at the 16:9 edges, outside the kept columns.

**Fix:** one shape for the whole picture, `xbox_video_aspect()` (`RECOMP_ASPECT`, limited to 4:3..16:9, default 16:9), with
`wide` = shape x 3/4:
- Hor+ (race 3D): projection m00 x 1/wide; front end 3D: m11 x wide (crops top and bottom, as at 16:9);
- race 2D pass: m00 x 1/wide; HUD objects move outward by 320 x (wide - 1) (`nfsu1_hud_shift(centre, aspect)`; 106.7 at
  16:9, 64 at 16:10, 0 at 4:3); FEng menus un-squeezed by wide;
- square pixels widen the 640 surface by wide; the present area is the whole picture at the shape, centred, bars where the
  window differs (`nv2a_post_present_area`); the crop path and `recomp_hud_shown_fraction` are gone.
The host sets the shape before the game starts (`set_picture_shape`: Picture row 4:3 / 16:9 / Screen, Screen = the main
display's mode via `hc_picture_aspect`). 16:9 keeps the exact factors (1/wide is worked out in double: 0.75f).

**Evidence:** unit tests (`hc_picture_aspect`, the HUD shift at 16:9, 16:10 and 4:3, the Picture row's values); a scripted
Quick Race in a 1728x1117 window, presented-frame shots (`NFSU1_PAUSE_TEST` + `NFSU1_OVERLAY_SHOT`) at race step 450 and in the
game's pause menu, at 16:9 (1.778), Screen (1.547) and 4:3: the race display and the pause menu are whole in all three.
Not checked: a display wider than 16:9 (gets 16:9 with bars), full-screen Screen on an external display, every front-end
screen at Screen (the 2D front end is the same stretched 640x480 picture at another width).

**Also:** the settings help strip had a fixed height of 4 lines and dropped the rest (the Show FPS help, the About text);
it now grows to the section's longest text (`menu_layout(W, H, help_lines)`, 4..16 lines), with a test that every help text
shows to its last word. The FPS number was red at the game's normal 30; its colours are now against 30.

## Game clock: Xbox step lock (2026-12-15)

**Cause.** The main loop `sub_0004DF80` measures each iteration's wall time and passes it to `sub_001410D0(dt)`, which
makes the game step (`t = dt x 1.0167 + carry`, clamped to 1/60-3/60 s, whole 1/3600 s ticks at `[0x2CA428]`, the
rounding carry at `[0x2CA430]`). So the physics step followed the Mac: 60-180 ticks in one race, different from run to
run and with every hitch, and 61 instead of the Xbox's 121-123 ticks at 60 fps. On the Xbox the title flips every 2
NTSC vblanks in a race, so its steps were 122 ticks on average (121/122/123 by the carry), 29.97 a second.

**Fix** (`engine/src/nfsu1_steplock.c`, `nfsu1_logic.c` `nfsu1_lock_*`, hooks in `nfsu1_hooks.c`):
- Default (the original game): every step gets the Xbox's frame time, the title's own flip interval in NTSC vblanks
  (`2 x 1001/60000` s in a race, `1001/60000` in the front end), and the title's arithmetic makes the ticks. Flips are
  paced to the vblanks the steps owe: on time the title's interval (2 in a race), late ones 1 vblank until caught up,
  more than 4 steps behind given up (a pause, never a burst). The rounding remainders `[0x2CA430]`, `[0x2CA42C]` are
  zeroed before a race's first step so every race starts in the same phase.
- Tweak **60 fps** (`NFSU2_FPS60=1`, off, "changes game"): a constant `dt` of 0.01672076 s (float `0x3C88F9FC`) every
  step, flipped every vblank. `dt x 1.0167` is 68/4000 s, so the carry stays 0 and every step is 61 ticks (1.0167 x
  wall). Physics differ by about 1-3 % from the Xbox's 122-tick steps. From the NFSU1 60 Hz study.
- Step clock: in a race, on the step thread, the 11 counter reads that feed game state (an effect-element seed, frame
  deltas and timer stamps) read a counter driven by the steps; every other read (profiling, streaming, the loop's own
  frame time, the replay wait, other threads, menus) keeps the real counter. Reader list: `docs/research/step-lock-30.md`
  section 9. Without it the shared random state drifted in 2 of 4 full races (an extra draw when an effect element
  outlived its wall-clock seed), though no car changed.
- Settings: no Frame Rate row; `fps` / `NFSU2_FPS_CAP` lines are dropped on update (`installer/install_steps.sh`), so an
  old 60 does not turn the tweak on. Test switches: `NFSU1_STEP_LOCK=0` (the old wall-clock step), `NFSU1_STEP_CLOCK=0`;
  proof tools `NFSU1_SEED`, `NFSU1_STEP_LOG`, `NFSU1_PAD_STEPS`, `NFSU1_PROBE`, `NFSU1_STALL`, `NFSU1_FLIP_STATS`, all off.

**Evidence** (M1 Pro, shared machine; Quick Race Olympic Square, 4 racers; `NFSU1_SEED=1234ABCD`; a 240 s run with a
step-indexed pad script from the green light; logs compared word by word for every racer's position and velocity,
the player's angular velocity and orientation, the race clock, the step and the random state):

| Runs | Mode | Host | Green steps compared | Result |
|---|---|---|---|---|
| A1 vs A2 | default (30) | - | 5365 | identical (all 8 racers, random state) |
| B1 vs B2 | 60 fps tweak | - | 10362 | identical |
| A1 vs S1, S2, S3 | default | stalls of 250 ms at step 1500, 150 ms at 400, 300 ms at 3000 | 5361, 5297, 5355 | identical |
| A1 vs F30 | default vs the study's build without the step clock | - | 5362 | identical |

Flip pacing (`NFSU1_FLIP_STATS=1`, every race window of 600 Presents): default 600 of 600 two vblanks apart, wall ms
p50 33.3-33.5, p95 34.0-34.1, max 34.5-34.9; 60 fps tweak 600 of 600 one vblank apart, p50 16.7, p95 17.2-17.6, max
18.4. Speed (A1): 4900 race steps in 163.4 s of wall time, 29.99 a second (on a 60.00 Hz display the simulation runs at
1.0167 x wall, the Xbox 1.0157); 60 fps tweak (B1): 4900 steps in 81.7 s, 60.0 a second, 61 ticks each (1.0167 x). Earlier study runs (`docs/research/step-lock-30.md` 4): a 300 ms host sleep changes
nothing; the S30/S60 split once seen was the proof tool's own pad timing (fixed: the script now writes
`XInputGetState`'s result on the game's thread). `ctest` 15/15, `tools/smoke.sh` OK, `tools/publish_check.sh` PASS.

**Not done / risks.**
- Display side: the count above was wrong (its "> 25 ms" bucket held 3, 4 and 5 refreshes alike); measured by
  `presentedTime`, 20 % of 30 fps frames were a refresh off. Fixed on 2026-12-15: "Present pacing" below.
- Loading screens and the race intro now flip at the title's own interval (2), as on the Xbox; before they were forced
  to 1. Menus stay at 1 vblank.
- The readers of the stamps at +0x294, +0x238, +0x7C were not found (section 9); not seen to matter in any run.
- Career, replays and split screen were not run with the lock.

## Settings audit (2026-12-15)

Every row of the settings menu was proven again in the running game, with the paused race frame as a fixed scene, the
control shots, costs and the 60 fps step log: [settings-audit.md](settings-audit.md). Found and fixed: Display mode
Window after Full Screen kept a window the size of the screen (SDL did not know the full-panel window's size; now
`apple_window_resize`), a wrong Square Pixels help, Gamma Warm and Show FPS help, a Master Volume default of 50 % (now
100 %), the README table. Open for the owner: the Effects default (Bloom is not the original look). The paused race
frame is a good test bench: open the settings menu while driving, change one row, close, shot, put it back.

## Own Mac host (2026-12-15)

The Mac host that came from nfsu2-ios (its main, performance report and QoS files; no license
upstream) was removed unread (`19ef9f4`) and written again as this project's own MIT code. The writer worked clean room: only
the fact sheet's "Mac host" section (boot order, threads and QoS, game files check, window, full screen and menu, overlay
hooks, event loop, quit, env switches, log lines) and the declarations of the rest of this tree; never the removed files, the
git history before the removal, the other repositories or the upstream copies. The dead NFSU2 mobile file `apple_game_state.*`
was deleted, not rewritten. `apple_window.m`, `apple_menu.m`, `apple_player.c` and `paths_ini.c` were already ours.

| File | What |
|---|---|
| `engine/src/apple/mac_main.c` | `main()`: boot order, game thread (16 MB stack, "game", user-interactive -1), event loop, full screen, Metal layer, the one quit |
| `engine/src/apple/mac_perf.m` | `RECOMP_FPS_LOG=1` `[perf]` lines (threads, thermal, APU, audio, frames) and `RECOMP_FRAME_CSV` |
| `engine/src/apple/host_calc.c/.h` | pure parts: env values, percentiles, stutters, busiest threads (test `host_calc`) |
| `engine/xboxrecomp/src/platform/darwin_qos.c/.h` | Win32 priority -> Darwin QoS class (test `darwin_qos`) |

Changes on purpose (against the fact sheet's description of the old host):

- **Layer made at boot.** The Metal view and its layer are made on the main thread right after the window, before the game
  thread starts; the renderer's `nv2a_mtl_host_layer()` only returns it. The old host made it on the renderer's first call with
  a synchronous dispatch to the main thread (a stall on the render thread at the first frame).
- **Quit** (`host_quit`): `[apple] quit (<reason>)`, `settings.ini` written once more, `xa2_pause(1)`, wait for the game's file
  writes (`xbox_file_wait_quiet(500, 5000)`, `[apple] quit: waited N ms ...` / `TIMEOUT ...`), `nv2a_mtl_wait_gpu(500)` (GPU and
  shader cache file), the frame CSV drained, `_exit(0)`. Cmd+Q and the close button arrive as `SDL_QUIT` (`window closed`).
- **Windowed again** goes back to the `NFSU2_WINDOW` size (1280x720 when unset) and resets the window level and shadow that
  the full-panel window set (it floated above other apps otherwise).
- **QoS:** priorities between LOWEST (-2) and IDLE (-15), which the table did not name, map to utility. `RECOMP_QOS=0` only
  when exactly `0`.
- **Frame times** (new, for `tools/bench.sh`): with `RECOMP_FPS_LOG=1` the perf thread prints every 10 s
  `[perf] frames: N flips in S s (F fps), frame ms p50 A p95 B p99 C max D, stutters K (> L ms)`; a stutter is an interval over
  twice the target (the step lock's 33.4 ms, 16.7 ms with the 60 fps tweak; with the lock off 16.7 ms, 33.3 ms with `NFSU2_FPS_CAP=30`, a lower `NFSU2_FPS_LIMIT` wins). `RECOMP_FRAME_CSV=<path>` writes
  `flip,host_us,interval_us` per flip (host time: `CLOCK_UPTIME_RAW` microseconds). The time is taken in the renderer's overlay
  hook (once per presented frame, after the drawable was acquired; the renderer offers no presented time to the host); the
  render thread only stores the stamp in a ring, the perf thread writes and counts every 250 ms. Off: the hook is the overlay's
  own function, no cost. Frames written as dumps (`RECOMP_GL_DUMP`) count as stutters here (the renderer's `[ftime]` skips them).

### Evidence (2026-12-15, M1 Pro, shared machine: no timing claims)

| Check | Result |
|---|---|
| Build, CTest | `tools/build_release.sh` OK; CTest 17/17 (new: `host_calc`, `darwin_qos`) |
| Smoke | `tools/smoke.sh` OK (75 s, 7 frames, last mean 17), exit by the smoke timer through the quit path |
| Static frames | route (`scratch/nfsu-migrate/bin/route.sh`, 95 s): f01200 pixel data bit-identical to `b2_r1` and `b2_r2` (the BMP header's image-size field differs: the renderer's dump writer fills it now); f01200_fxaa 2 bytes off by 1, as in the renderer's evidence |
| `[perf]` | `RECOMP_FPS_LOG=1` route: CPU, APU, pacing, audio, ring and frames lines every 10 s; in race e.g. `596 flips in 10.0 s (59.6 fps), frame ms p50 16.69 p95 16.99 p99 17.20 max 79.69, stutters 2 (> 33.3 ms)` (the 2 are the dump frames); the game thread and guest threads at p47 (user-interactive) |
| CSV | `RECOMP_FRAME_CSV`: 4,955 lines for 95 s, header and intervals as above |
| Exit Game | overlay script (open, rows down to the bar, Exit Game, confirm): `[apple] quit (Exit Game)`, `waited 0 ms`, exit 0 |
| Cmd+Q | System Events keystroke: `[apple] window closed`, `[apple] quit (window closed)`, exit 0 |
| Full screen | overlay Display row Window / Full Screen twice: `full screen off`, `window over the whole panel`, `full screen on` |
| Cmd+Option+F | `[fps] counter on` |
| Crash reports | none in `~/Library/Logs/DiagnosticReports` (real and throwaway HOMEs) for these runs |
| Gate | `clean-room-gate.sh engine/src/apple`: 0 hits. On `engine/xboxrecomp/src/platform` the gate (its list updated during this work) reports 92 hits, all in `win32_compat.c` code older than this rewrite (xboxrecomp's Win32 shim; only the QoS include line is new); the new `darwin_qos.c/.h` alone: 0 hits |

Not proven: F11 (a synthetic F11 did not reach the game; macOS may take it for Show Desktop; the same function is proven
through the overlay), the window level after leaving full screen (logged, not looked at), the virtual pad hotplug test, the error box without game files, headless mode, a save written at the
moment of quit, and any timing claim.

## Present pacing: every frame for whole refreshes (2026-12-15)

**Cause.** The flip that ends a frame reaches Metal just after the emulated vblank that retires it (0-0.7 ms after).
`presentDrawable:afterMinimumDuration:` showed it at the first display refresh after the GPU finished, 12-19 ms later.
On the 120 Hz ProMotion panel that is 2 or 3 refreshes depending on the GPU time of each frame, and the present phase
lock (`nv2a_post_pace_shown`) measured its error modulo the 60 Hz vblank period: 30 fps frames land on both 120 Hz
phases of it, so it read a 4-8 ms error that never settled (mean 6 ms) and kept moving the vblank. A ProMotion panel
also does not show a frame at the time asked for, but at its own next step after it (seen 0.6 ms early or 3.4 ms
late), so a request off its grid came out a refresh early or late by turns.

**Fix** (`engine/xboxrecomp/src/nv2a_metal/mtl_pace.c`, `mtl_render.m` `present`, `nv2a_post.m`; default
`NFSU2_PRESENT`, display sync paced; `sync` and `free` unchanged):
- each frame is shown `lead` refreshes after its own vblank (start 2; a frame shown a refresh late adds one, at most 4,
  never shrinks in a run), with `presentDrawable:atTime:`; the time is rounded to the display's own grid, a whole
  number of refreshes after the last frame it showed (`presentedTime`). The vblanks are evenly spaced, so the frames
  are;
- the refresh period is the main screen's highest rate (`NSScreen.maximumFramesPerSecond`, read once on the main
  thread); the phase lock takes its error modulo that period, with the vblank on the grid (`NFSU2_PRESENT_PHASE`
  default 0, was 9000 us);
- `RECOMP_PRESENT_LOG=<file>`: one line per shown frame (handed over, shown, vblank due, target). Off by default.
- No change to the game: the flips, the step lock and the vblank count are the same; only when Metal shows a frame.

**Evidence** (M1 Pro 120 Hz ProMotion; same fixed-seed race and pad script as "Game clock"; intervals between
`presentedTime` of the race's frames, in 120 Hz refreshes):

| Run | Frames | Intervals | p50 / p95 / max ms | Shown after its vblank |
|---|---|---|---|---|
| 30 fps before (V-30) | 5303 | 3: 654, 4: 4244, 5: 396, 6+: 4, 1-2: 4 | 33.3 / 37.5 / 79.2 | 15.4 ms p50 (12-24) |
| 30 fps after (X-30) | 5366 | 4: 5365 | 33.3 / 33.3 / 33.3 | 24.8 ms (3 refreshes) |
| 60 fps before (V-60) | 10904 | 1: 485, 2: 10176, 3: 242 | 16.7 / 20.8 / 25.0 | 24.0 ms |
| 60 fps after (X-60) | 10905 | 2: 10903, 4: 1 | 16.7 / 16.7 / 33.3 | 32.7 ms (4 refreshes) |

An intermediate try (W: the vblank plus whole refreshes, not rounded to the shown grid) stayed off (30 fps: 3: 528,
5: 305), which is how the ProMotion step was found. Phase lock error in a race: before 6.0-6.3 ms mean, after 0.01 ms.
Step logs of V, W, X at 30 and at 60 are identical (every racer, random state; 5304 and 10362+ green steps); V also
matches the "Game clock" runs A1 and B1. `ctest` 16/16 (new `mtl_pace`), smoke OK, `publish_check` PASS.

**Cost and limits.** A frame is now shown 3 refreshes (25 ms) after its vblank at 30 fps and 4 (33 ms) at 60 fps,
where it was 12-24 ms: about 9 ms more delay at 30. Not measured: a 60 Hz panel (expected 2 refreshes at 30 fps,
1 at 60; covered by the unit test only), an external display, a window moved between screens (the rate is read
once).

## Own USB and pad code (2026-12-15)

### What was removed and how it was rewritten

The USB host controller model and the emulated pad (`engine/xboxrecomp/src/usb/ohci.c`, `usb_gamepad.c/.h`) were sp00nz's
xboxrecomp (MIT) plus about 760 lines from other ports (two pads, hotplug, bus addresses, the held done queue, the non-Windows
MMIO route, the pad script). Those lines were removed (`0e6574d`), leaving sp00nz's text, which on macOS ran no USB model at all.
A writer who saw only a fact sheet of behaviour (not the removed code, not the history before the removal, not the other ports)
filled the gaps; sp00nz's text stays, with its file headers. A gate script compares the identifiers in `src/usb` and `src/input`
with a list taken from the removed code (kept outside the repository): 0 hits.

| File | What |
|---|---|
| `usb/usb_pad_core.c/.h` (ours, MIT) | the 20-byte input report, the 6-byte rumble report, button names, the `RECOMP_PAD_SCRIPT` and `RECOMP_PAD_CMD` formats; pure |
| `usb/ohci_core.c/.h` (ours, MIT) | bus address to guest address, the done queue (push, publish only while WDH is clear), which pad a transfer is for, the pad-port plan from `RECOMP_USB_PORT/PORT2/PADS`, atomic set/clear of `HcInterruptStatus` bits (the guest's write-1-to-clear and the controller thread's sets race otherwise); pure |
| `usb/ohci.c` (sp00nz + ours) | per-pad control pipes and ports; a port reset resets the pad on it; every descriptor access through the bus mapping; a short IN without bufferRounding completes with DATA UNDERRUN (9); a dump of any TD that fails (first 32; hardware words, then the driver's own words at TD+16..28); the held done queue (`HcDoneHead` survives the WDH acknowledge, published each tick); the ISR under the guest lock (`xbox_gil_isr_begin/end`), with its context and stack slice logged on change; the thread pinned as an interrupt (`xbox_guest_pin(1)`), no 30 s give-up, pad 1 plugged once the driver is operational, the other pads following the host's pads every 250 ms after pad 1 has an address; on macOS the registers routed with `xbox_MmioRegister` and the thread started |
| `usb/usb_gamepad.c/.h` (sp00nz + ours) | per-pad address and configuration, bus reset, SET_REPORT, present query, rumble out (repeats dropped, `RECOMP_RUMBLE_TRACE`), the report per pad (host pad, `RECOMP_PAD_PRESS` on pad 1, script, then `usb_gamepad_report_hook(pad, &byte2)`) |
| `input/xinput_device.c` | Windows branch: LB = White, RB = Black like the SDL branch; the unused "overlay owns the pads" flag and the once-a-second rescan fallback for hosts that never call `xbox_input_rescan()` are gone (neither is built on the Mac) |
| `engine/tests/test_usb_pad.c` | CTest `usb_pad`: report bytes, rumble parse, name order, script parse and windows, command line, bus mapping, done queue against a fake HCCA, pad lookup, pad-port plan, atomic bit set/clear |

Switches (unchanged): `RECOMP_USB`, `RECOMP_USB_TRACE`, `RECOMP_USB_HC`, `RECOMP_USB_NDP`, `RECOMP_USB_PORT` (pad 1's root port,
0-based), `RECOMP_USB_PORT2` (pad 2's, default the other port), `RECOMP_USB_PADS=1` (one pad), `RECOMP_PAD_PRESS`,
`RECOMP_PAD_SCRIPT="<ms>:<buttons>:<hold ms>,..."` (clock from pad 1's first report, at most 64 steps), `RECOMP_PAD2_SCRIPT`
(the same for pad 2, puts it on the bus), `RECOMP_PAD_CMD=<file>` (`buttons[:hold_ms]`, read and deleted every 50 ms),
`RECOMP_RUMBLE_TRACE`, `RECOMP_INPUT_DIAG`.

### Evidence (2026-12-15, M1 Pro, shared machine: no timing claims)

Route: `scratch/nfsu-migrate/bin/route.sh` (scripted menus and Quick Race through `RECOMP_PAD_SCRIPT`, 95 s, throwaway HOME),
the baseline binary built from `85c94a0` (before the removal) run once, this build twice, back to back.

| Check | Result |
|---|---|
| Gate | `clean-room-gate.sh` on `engine/xboxrecomp/src/usb` and `src/input`: 0 hits, exit 0 |
| Build, CTest | `tools/build_release.sh` clean (no warning in `src/usb`); CTest 16/16, incl. the new `usb_pad` |
| Smoke | `tools/smoke.sh` OK (75 s, last frame mean 16) |
| Route | all three runs reach the smoke timer with 36 dumps; all 27 `PAD1: step` lines in each |
| f01200 | bit-identical in the baseline run and both runs of this build (f00300 too) |
| Race frames | f03600: in the race, same scene, the car at another place (as between any two runs); f05100: the pause menu from START at 80 s in all three. Checked by eye |
| `[OHCI]`/`PAD` lines | same sequence and values as the baseline: `2 pad(s) on HC0`, `device arriving on port 1`, `HcHCCA = 0x039F1000, HcControlHeadED = 0x039F16A0`, the ISR at `0x001F2297` with `[context]=0xFED00000`, stack slice 1, one DATA UNDERRUN on the same TD (`039F2F20`, ep 0, cc 9: a short descriptor read, normal), `periodic slot 0 -> ED 039F1640`, `pad 1 (address 1, port 1) polled`, no STALL. Only the wording of the underrun dump differs (our own lines) |
| Second pad | `RECOMP_PAD2_SCRIPT=20000:start:150` (60 s): `pad 2 plugged into port 2`, enumerated at address 2, `pad 2 (address 2, port 2) polled`, `PAD2: step 0 at 20005 ms`, rumble `0000 0000` reached both pads (`RECOMP_RUMBLE_TRACE=1`), clean exit |
| Host hotplug | `NFSU2_PAD_HOTPLUG_TEST=37`, 60 s: clean exit, no abort |

Not proven: unplugging a USB pad while the game runs (a script pad stays plugged and no second host pad was at hand), a real pad's
buttons and rumble felt on a controller, `RECOMP_PAD_CMD` (unit test of its line only), the Windows and SDL branches of
`xinput_device.c` (not built on the Mac), and any timing claim.


## Own pushbuffer executor (2026-12-15)

### What was removed

The pushbuffer executor is sp00nz's xboxrecomp code (MIT): `nv2a_pb_exec.c`, `nv2a_pb_scan.c`, `nv2a_backend.h`. Other ports
had added to it (raw batches for the Metal renderer, the vertex-program interpreter, culling, the driver side of flips and
software methods, near-plane clipping, statistics), and `src/d3d/d3d8_null.c` came with them. Those hunks were removed
(`45bd945`) and written again by a writer who never saw them: only the behaviour description (37 points), sp00nz's own
code, the worktree at that commit and NV2A hardware documentation.

### How it was rewritten

| File | What (ours, MIT) |
|---|---|
| `kernel/nv2a_backend.h` | `Nv2aRawBatch` (field order and meaning kept, the renderer is unchanged), `draw_raw`, `NV2A_BACKEND_RAW_DIRECT`, surface clip origin, `nv2a_pb_reg_dirty()` |
| `kernel/nv2a_vsh.c/.h` (new) | vertex-program decode and CPU interpreter (MAC and ILU units, `a0`, constant writes, the fixed precision rules); the position slice of a program for culling (backward liveness, forward typing of `oPos.x/y/w`, the XDK fast form) and its evaluator; the program hash |
| `kernel/nv2a_vtx.c/.h` (new) | attribute formats (D3DCOLOR, S1, F, UB, S32K, CMP), `SET_VERTEX_DATA*` current values, the position box, fixed-function screen position, the off-screen test with a 2-pixel margin, near-plane clipping |
| `kernel/nv2a_pb_exec.c` | register shadow and dirty blocks, vertex epoch, transform-program and constant upload with generations, raw batches (attributes as stored), the software-method trap (hooked and unhooked), flip retire and stall, the pattern-colour fence, bulk method runs, culling with its check mode and statistics, the CPU back-end path |
| `kernel/nv2a_pb_scan.c` | `DMA_GET` follows the walk; bulk runs handed to the executor |
| `d3d/d3d8_null.c` | the D3D8 entry points return no device (the game draws through the pushbuffer) |

sp00nz code taken: none beyond what these files already held. sp00nz's `nv2a_vsh_interp.c` was read but not used: the
culling check needs our slice and the precision rules of the description, so the interpreter was written for them.

Test: `nv2a_exec` (CTest, 96 checks): decode fields, every MAC and ILU opcode with the edge values (RCP 0, RCC clamp, LOG 0,
LIT, ARL rounding), paired MAC+ILU writes, constant writes, the XDK slice (fast form equals the general evaluator bit for
bit on 300 random cameras; every random vertex inside a box lands inside the corner bound), programs that must not be culled
(constant writes, no FINAL, quadratic `oPos`, skinning input, input-indexed `a0`), attribute formats, `SET_VERTEX_DATA*`,
the position box (NaN, infinity, w != 1 not eligible), the margin, the fixed-function bound (2,000 random matrices: a culled
box never holds a visible point), near-plane clipping.

### Evidence (2026-12-15, shared machine: no timing claims)

Route `scratch/nfsu-migrate/bin/route.sh` (95 s), baselines `b2_r1`/`b2_r2`, baseline binary `base85` run the same way.
Dumps compared on pixels (`cmp -i 54`): the renderer's BMP writer now fills `biSizeImage`, the `b2_*` dumps have 0 there;
the baseline binary differs in the same two bytes.

| Check | Result |
|---|---|
| Build, CTest | `tools/build_release.sh` clean; CTest 16/16 (new `nv2a_exec`) |
| Smoke | `tools/smoke.sh` OK (75 s, last frame mean 16) |
| Gate | `clean-room-gate.sh` on `src/d3d`: 0 hits. On the package's files (`nv2a_pb_exec.c`, `nv2a_pb_scan.c`, `nv2a_backend.h`, `nv2a_vsh.*`, `nv2a_vtx.*`, the test): 0 hits. The whole `src/kernel` still has hits, all in files outside this package (`kernel_bridge.c`, `xbox_memory_layout.c`, `guest_vmem.c`, `kernel_*.c`, `xbox_devbus.c`) |
| f01200 | pixel-identical to `b2_r1` and `b2_r2` in all 6 runs of the new code (default, check mode, `RECOMP_CULL=0`) and in the baseline binary's run |
| f00900 | pixel-identical to both baselines in the first run (also its `_fxaa`); the intro movie at another frame in the other runs, as in the baseline binary's own run (15.6 dB from `b2_r1`): boot timing |
| f02100, f02400 | not identical in any run, the baseline binary's included (18.5 / 15.9 dB from `b2_r1`, one menu step off). The new binary's first run shows the same screen as `b2_r1` (39.2 dB, animated detail) |
| Race frames, `RECOMP_CULL=0` | same scene, all geometry, the car stopped at another place (race clock 13.47 / 10.65 / 10.44 s at f03600 in default, `CULL=0` and baseline runs); the real-time pad script meets another frame timing, so no bit comparison is possible |
| `RECOMP_SURF_LOG=1` | 13 surfaces, list identical to the baseline binary's |
| `RECOMP_DRAW_STATS=1`, in race | new: 2461-2593 draws -> 1319-1434 calls, 1130-1167 instances appended per frame; baseline binary: 2447-2531 -> 1293-1384, 1144-1153. Executor: about 4-8 batches per frame off screen and skipped, 8 not tested (program), 85-94 behind the eye, tested = draws - 8; baseline binary 6, 8, 88, the same tested count |
| `RECOMP_CULL_CHECK=1` | 0 mismatches over three whole routes |
| Cull statistics | `program lookups 167,754` / `168,156`, `analysed 5` (totals over the route) against the baseline binary's 167,510 and 5 |

Not proven: the CPU back-end path (not on the Mac picture path, never run here); the software-method and flip paths without
the game's hooks (this game hooks both); `RECOMP_TRACE_FLIP` traces only compared by reading; any timing claim.
Deliberate small differences from the description: a NaN or infinite position makes a batch not eligible for culling
(keeps it, safer than dropping the value); RCC denominators above 1e18 in the slice are not culled; the trap and flip hook
flags are kept apart; `d3d8_GetDevice` (declared nowhere) and the unused resolve/hook entry points were not brought back.

## Pause: the settings menu pauses a race (2026-12-15)

**What.** Opening the settings menu (F1, Cmd+, or Back + Start) while driving in a race makes the game show its own pause
menu, so the race timer stops. On close nothing is sent: the game's pause menu stays and the player drives on with Start,
as on the console. Outside a running race (the game's menus, before the green light, its own pause, after the finish) no
press is sent and the game keeps running behind the menu.

**Method** (`engine/src/nfsu1_host.c` `overlay_host_pause` and `nfsu1_pause_pad_state`, decision `nfsu1_pause_read` in
`nfsu1_logic.c`, hook in `nfsu1_hooks.c` `sub_001ED1F7`):
- The overlay calls `overlay_host_pause(1)` on its render thread; it only counts the opening (atomic).
- On the game thread, after the title's own `XInputGetState` (`sub_001ED1F7`, once per game step; only the first
  successful read of a step counts), the first read after an opening decides once: **driving** = flow `[0x283434]` is 6
  and the race clock `[[0x273868]+0x14]` is non-zero and changed since the previous step's read. Only then is Start
  (`0x10`) ORed into the returned `XINPUT_STATE` buttons (+4) with an unseen packet number (+0 xor `0x80000000`), for at
  most 3 reads, let go as soon as the clock stops. The clock must stop within 30 more reads (`[pause] the game is
  paused`), else `[pause] not confirmed` and no retry.
- The press goes in after the menu's input block (the block is applied to the host pad, upstream of the title's read), so
  it reaches the game while the menu holds the input.
- Not already paused: a stopped clock is not "driving", so a Start can never un-pause the game's own pause or act on the
  finish. Before the green light the clock is 0; a button there skips the race intro (seen in a run where the route's
  presses reached the countdown: green light at race step 194 instead of 391), so no press is sent.
- The chord: Back or Start alone reaches the game 120 ms late (at once, as a 2-read press, when let go sooner); once both are
  down neither reaches the game until let go (`nfsu1_chord_guard`, `engine/src/overlay/nfsu1_pad.h`, port 0). Before, the
  first button of a Back + Start chord reached the game. The kit core does not have this guard (design B.8); it is in the
  port's pad glue.

**Game facts** (found with the step-lock tools: `NFSU1_SEED`, `NFSU1_PAD_STEPS` with `start`, `NFSU1_STEP_LOG`):
- `[[0x273868]+0x14]`, the race clock (0 until the green light), advances 120 or 160 every step while driving and stops
  while the game's pause menu is up; the game clock `[0x2CA448]` and the 60 Hz counter `[0x253144]` keep running in the
  pause. The random state `[0x2503E8]` does not change while paused.
- Start pressed for 3 steps while driving: the clock stops 3-4 steps after the press; Start in the pause menu: it runs
  again 9 steps later (the menu's closing animation).

**Evidence** (2026-12-15, M1 Pro, shared machine; Quick Race Olympic Square; `NFSU1_SEED=1234ABCD`; a step-indexed pad
script; the menu opened and closed by race step with the proof tool `NFSU1_PAUSE_TEST="<race step>:open|close|shot"`
(F1 through the overlay's own key path), the front end by `NFSU1_OVERLAY_SCRIPT`; green light at race step 391; every
opening 300 steps = 10 s; shots 10 steps before, 150 in, 20 after the close, and 130 after):

| Case (race step of the opening) | Runs | Start sent | Race clock | After the close |
|---|---|---|---|---|
| Front end (wall 24-34 s, flow 3) | 9 | no | - | route went on |
| Before the green light (r200, the intro) | 3 | no | ran on from 0 (race started behind the menu) | - |
| Straight driving (r491) | 3 | yes | stopped at r495 (3-4 steps, 81-102 ms after the opening step), held at 14080 for the whole 10 s | game's pause menu stayed; runs again only after the scripted Start (r840) |
| Mid-drift (r556, steering at 18 m/s) | 3 | yes | stopped at r560, held at 22920 | same, runs again r905 |
| Crash (r570, the step the car hits: 19.6 -> 11.8 m/s) | 3 | yes | stopped at r574, held at 24800 | same, runs again r919 |
| The game's own pause already open (Start at g600, menu at r1050) | 3 | no (`stopped: paused`) | held at 35120 | still paused; runs again only after the scripted Start (r1399) |
| Drag, the last 2 s: the engine blows (throttle and nitrous held, no shifts, speed 0 from r680), the clock runs on until r754, then the results; menu at r694 | 3 | yes | ran on to 49240 and stopped at r754 (the race end); `[pause] not confirmed` | the results; every step r391-r1029 identical to the runs without the Start (race clock, all 8 cars, random state) |
| Drag results (menu at r800, 46 steps after the end) | 3 | no (`stopped: paused or finished`) | stays 49240 | the results, unchanged |

All three runs of each case gave the same steps and clock values. Nothing leaked on close: in every paused case the clock
stayed stopped until the scripted Start 40 steps after the close (no press from the menu, no Start from the chord).

The drag route: Quick Race, Drag, the first unlocked track (`NFSU1_OVERLAY_SCRIPT` presses), pad `rt` (throttle) and `b`
(nitrous) held. The car blows its engine (the game shows "Blown Engine"): in the last 2 s of that race the clock still
runs, so the Start is sent, but the game does not open its pause menu there; the press had no effect at all (step logs
compared with the menu-never-opened run). So the menu does not pause in that short window; the game runs on behind it,
as before the green light.

**No change without the menu** (the gameplay rule): the same full route with the menu never opened, the build of this
change against the build before it (`NFSU1_SEED=1234ABCD`, 240 s, 5758 race steps): the step logs are identical in every
field before `|` (race clock, positions, velocities, angles, all cars, random state), with the step index, the frame
time `in=` and the clocks taken relative to the race start. No `[pause]` line in that run.

**Not proven:**
- The last 2 s of a race that ends at the finish line (a scripted circuit or sprint finish was not reached); only the drag
  race's blown-engine end was run. If the game ignores Start there too, the result is the same as above (no pause, no
  effect); if it took the Start after the finish the clock is already stopped then, so no press is sent.
- No manual play with a real pad; the chord guard is proven by unit tests (`engine/tests/nfsu1_pad_test.cpp`), not live.
- Port 0 only: the press goes into the first pad read of each step, which is port 0's in every log here.



## Own guest kernel code (2026-12-15)

**What was removed.** The guest kernel and timing code that came with nfsu1-sw (and through it ideas from other
ports) was cut out of 18 files in `engine/xboxrecomp/src/kernel` and `src/platform`, and `xbox_devbus.c` was deleted:
the guest CPU lock, IRQL and dispatch lock, kernel depth and safe suspend, guest thread objects and deferred thread
start, guest-resident events and semaphores, kernel timers, vblank delivery and the register holds, the GPU register
threads, the contiguous arena, MMIO routing, AC'97 plain mode and the DSP ack word, the Win32 handle registry, the
kernel file paths, widescreen flags and quiet logging. sp00nz's MIT code in those files stayed.

**How it was rewritten.** From behaviour descriptions only (one facts sheet, item by item), never from the removed
text. New files, all MIT:
- `guest_sched.c`: the guest lock (a FIFO ticket lock: a critical section, a condition variable and 1 ms waits that
  set `g_gil_contended` so the holder yields at its next function entry; optional eager hand-over by priority), the
  dispatch lock (taken when a thread crosses DISPATCH_LEVEL; it gives the guest lock up while it waits, so a DPC that
  holds DISPATCH and wants the guest lock cannot deadlock), the kernel-depth table (a thread is suspended only outside
  kernel calls), the KTHREAD (TIB VA) to host thread table, and deferred start (a new thread is created suspended and
  started at its creator's next released kernel call, or after 5 ms).
- `xbox_devbus.c` (its own CMake target again): level-triggered interrupt lines with a wake event, and the published
  physical range of the contiguous arena.
- `ktimer_table.h`, `vblank_hold.h`, `contig_arena.c/.h`: the timer table, the vblank hold word and the contiguous
  arena as small pure units, so they are unit-tested and the runtime uses the same code. The timer rules: a set resets
  the signal before the entry is published, and an expiry signals inside the timer lock; the DPC runs outside it. The
  vblank hold is one word (0 / -1 held until the DPC starts / end microsecond), changed by compare-and-swap only. The
  arena reuses freed blocks (first fit, merges neighbours, gives the top back), starts above the loaded image and only
  ever widens the published physical range.
- `kernel_bridge.c`, `kernel_hal.c`, `kernel_thread.c`, `kernel_sync.c`, `xbox_memory_layout.c`, `win32_compat.c`,
  `kernel_file.c`, `kernel_path.c`: the call sites, written again (guest lock brackets around DPCs, ISRs, APCs and the
  thunk wrapper; IRQL transitions; safe-point NtSuspendThread; the timer thread loop; the GPU register, flag and tick
  threads; MMIO table; handle registry; directory handles and paths).

**sp00nz code taken** (MIT, credited in place): the case-insensitive lookup `fold_case` in `kernel_path.c` (from
`8f6c290c`), and the timer entry layout and 256-slot table, moved into `ktimer_table.h`. sp00nz's guest CPU lock
opt-in was not used.

**Fixed on the way** (both in kept sp00nz code, made visible by switching the game's defaults on):
- `RECOMP_EXT_VMA=1` (now a game default, as before) hung the boot: `host_free_run` loops while the host reports free
  memory, and the POSIX shim reports free memory with size 0. It now leaves that case to the fixed-address reservation,
  which fails safely if the range is taken. 191 MB are reserved above the RAM mirrors, as before. A one-time line
  `Extended VMA: first guest page above RAM mapped at ...` says when the title maps there: it never did in any run below.
- AC'97 plain mode (the game's default) unmapped the APU's 512 KB registers for the Windows fault trap; the lifter's
  block copies then crashed on them. Plain mode now leaves them mapped and logs the baseline line.

**Vblank pacing (2026-12-15).** The vblank period, the shared due time, the `RECOMP_VBLANK` switch, the timer thread's
wait timeout and the final exact sleep were written again from a behaviour description, on the pure rules of
`vblank_sched.h` (`vblank_switch_on` and `vblank_exact_gap_us` added, with tests). The exported `xbox_vblank_nudge`,
`xbox_vblank_period_us` and `xbox_vblank_next_us` keep their names and behaviour.

**Review fixes (2026-12-15).**
- The NV2A interrupt words (PMC_INTR_0, PCRTC_INTR_0, PGRAPH_INTR) are changed only by atomic and/or: the vblank tick,
  the register threads and the executor's software-method traps set and clear different bits of the same words from
  different threads, and a plain read-modify-write could drop one (a stalled trap or a flip that never retires).
- `xbox_guest_thread_open` replaces a borrowed handle: the thread table hands out a new reference, taken under its
  lock, which the caller closes.
- `RECOMP_EXT_VMA=0` (or empty) turns the extended VMA off; the game default stays 1.
- The APU sample counter is ticked in backing memory only where no device model owns the register (in plain mode the
  emulated APU answers for it).
- The timer thread and lock are made once (InitOnce); the watchdog's peek at a timer's event, and putting an
  auto-reset signal back, happen under the timer lock.
- A thread that ends while raised, or holding the guest lock, gives both back. The guest lock's wait holds off
  pthread cancellation (TerminateThread) while its mutex is held. A wait-all over more than 64 host objects returns
  STATUS_INVALID_PARAMETER instead of leaving some out.
- **NtSuspendThread on POSIX may wait up to 100 ms.** The shim cannot stop a running thread, so it suspends only at a
  safe point: while the target is inside a kernel call it is resumed, the caller yields, and it tries again, for at
  most 100 ms; then it suspends anyway (the count is all the shim keeps).

**Evidence** (shared, loaded machine: no timing claims; old = the step-lock branch built with the removed kernel):

| Check | Result |
|---|---|
| `tools/build_release.sh`, `ctest` | builds; 18/18 (new: `guest_sched`, `kernel_parts`) |
| Unit tests can fail | moving the timer reset after the publish makes `kernel_parts` report a lost signal |
| `tools/smoke.sh 75` | OK |
| Contiguous arena | the free addresses and block counts in the log equal the old kernel's |
| Route (Quick Race, 95 s), 2 runs each | race reached and paused, as with the old kernel. Frame 1200 is byte-identical between a new and an old run, and differs between two runs of the same build: the route's wall-clock presses land on either side of a load |
| `tools/smoke.sh 75` dump count | 4 with either kernel |
| Boot movies, no input, 120 s | na_boot, PSA and the intro play to their end in the same order and at the same pace as with the old kernel; the logo comes up at 113-115 s in both |
| Step logs, seed 1234ABCD, pad script, old vs new, default lock | identical over 2379 green steps (8 racers, random state) |
| Same, `NFSU2_FPS60=1` | identical over 4853 green steps |
| Same, `NFSU1_STALL=850:300` | identical over 2353 green steps, and equal to the runs without the stall |
| `RECOMP_TIMER_DROP_TEST=90` | one firing dropped; the title's watchdog caught it 3.5 s later and fired it; the run went on |
| Race starts | 22 with no hang or crash: 2 runs of Pause, Restart, OK (first start + 7 restarts each), and 6 route, step-lock and drop-test runs. The old kernel restarts at the same steps |
| Front end and race in turn | 2 x 600 s (20 min): race, Pause, Quit, OK, car select, loading, race, twice per run; no hang or crash; the old kernel does the same. Only 2 round trips per run: `RECOMP_PAD_SCRIPT` takes at most 64 entries |
| Extended VMA | reserved in every run; never used (no line) in boot, menus or races |
| Clean-room gate | `src/kernel` hits only in `nv2a_pb_*` (another package), `src/platform` 0 |

## Performance

Measured on 2026-12-15 with 0.2.0 (binary sha1 `e5d8fd14af`), on a MacBook Pro M1 Pro, macOS 27.2.1,
the built-in Liquid Retina XDR display, a window (not full screen), on AC power, thermal state nominal.

Method: `tools/bench.sh <binary> <stage> <label>`, the same scripted Quick Race route each run, 1 discarded warm-up and 3
timed runs of 82 s per stage, the median row reported. Frame figures come from the host's `RECOMP_FRAME_CSV` (every
presented frame), race part only: the loading window after the track opens is left out. A stutter is a presented frame
over twice the target (66.7 ms at 30 fps, 33.3 ms at 60 fps). Each run starts with a fresh throwaway HOME, so the shader
cache is empty: these are the figures of a first race, the worst case. A run starts only when the CPU is at least 75 % idle
(the first 4 stages used the 1-minute load average below 1.5, the gate before `614eaaf`; same binary).

| Stage | Frame rate | fps | p50 ms | p95 ms | p99 ms | max ms | stutters |
|---|---|---|---|---|---|---|---|
| Original: 4:3, 1x, no effects | 30 | 30.00 | 33.34 | 33.83 | 34.17 | 34.74 | 0 |
| Picture 16:9 | 30 | 30.00 | 33.34 | 33.80 | 34.08 | 34.56 | 0 |
| Picture 16:10 | 30 | 30.00 | 33.34 | 33.80 | 34.18 | 34.48 | 0 |
| Picture 16:10, Fill | 30 | 30.00 | 33.33 | 33.81 | 34.16 | 34.59 | 0 |
| Resolution Scale 1x | 30 | 30.00 | 33.34 | 33.47 | 33.56 | 33.81 | 0 |
| Resolution Scale 2x | 30 | 30.00 | 33.33 | 33.79 | 34.18 | 34.53 | 0 |
| Resolution Scale 3x | 30 | 30.00 | 33.34 | 33.77 | 34.16 | 34.45 | 0 |
| Resolution Scale 4x | 30 | 30.00 | 33.33 | 33.77 | 34.17 | 34.57 | 0 |
| Effects: bloom | 30 | 30.00 | 33.34 | 33.81 | 34.14 | 34.64 | 0 |
| Effects: ambient occlusion | 30 | 30.00 | 33.33 | 33.81 | 34.20 | 34.68 | 0 |
| Anti-Aliasing (FXAA) | 30 | 30.00 | 33.33 | 33.76 | 34.13 | 34.58 | 0 |
| Anisotropic 16x | 30 | 30.00 | 33.33 | 33.82 | 34.22 | 34.56 | 0 |
| Square Pixels | 30 | 30.00 | 33.33 | 33.78 | 34.18 | 34.45 | 0 |
| 60 fps tweak, 1x | 60 | 60.00 | 16.67 | 17.33 | 17.64 | 17.95 | 0 |
| 60 fps tweak, 2x | 60 | 60.00 | 16.67 | 17.28 | 17.62 | 17.92 | 0 |
| 60 fps tweak, 4x | 60 | 60.00 | 16.67 | 17.38 | 17.64 | 18.07 | 0 |

What it shows: at every stage the game holds its target exactly, with no presented frame more than 1.5 ms late. The frame
rate is locked, so these figures show steadiness, not headroom: how much time the GPU has to spare is not measured
(the bench does not record GPU time).

The host also prints a `[hitch]` line for any frame over 50 ms. Its count starts when the track opens, so it includes the
loading window that the frame figures leave out. About half the median rows show one such line (52 to 65 ms); no frame of
the race part was over 34.7 ms at 30 fps or 18.1 ms at 60 fps. Which moment of the load the line comes from is not
checked.

Not measured: Macs other than the M1 Pro (base M1, M2 and later), full screen, external displays, and a warm shader cache.


## Settings menu fixes after the owner's playtest (2026-12-15)

Kit commit `5b9980b` (overlay core), copied unchanged into `overlay/` here.

- **Rows under the help panel.** The layout already ended the rows area where the help panel starts (`menu_layout`, now a
  pure function with tests). What hid focused rows: the first list item forced the scroll to 0, so on the 18-line key table
  of Controls the focused lines past the view were never scrolled to; a focus in the footer reset the scroll to 0; a resize
  did not make the focus follow. Graphics at 2560x1440 and 3456x2234 was fine in the 0.2.0 code (shot `base/`), so that part
  of the report is not reproduced; the same follow logic is used for every list. `nfsu1_table_test` checks every focus of
  every section at 4 window shapes and fails on the old code.
- **Test controller.** Hold B (east) for 1 s to leave the test; a short press only lights the button. Esc, a click and
  Back + Start as before. Hint in the test, the footer and the row's help. Real pad presses not tried (no pad at hand);
  the logic is tested with an injected pad (`NFSU1_OVERLAY_PAD`).
- **Open folder.** The footer says "Opened in Finder. It is behind the game window." for 4 s; the help says Cmd+Tab.
- **FPS counter** (`nv2a_post.m`, counter code only): no box, digits with a dark outline, corner and size rows (cell =
  height/240, /160, /120; Large is the old size). Top number = presents counted in a window of at least 1 s divided by its
  length; bottom = the longest interval between two presents in the window (slowest frame, not an average). Both are
  measured at every present, not targets. Check over a 95 s run with the counter on (`RECOMP_FPS_LOG=1`, which now also logs
  `[fps-counter]` lines, and `RECOMP_FRAME_CSV`): 92 counter windows = 3301 frames, the CSV 3302 flips in the same windows;
  race windows 30 fps / 34 ms, front end 60 fps / 17 ms, as the CSV; hitches show in both. It reads exactly 30 or 60
  because the step lock and the 60 Hz display pacing present at exactly those rates. The counter's time is taken when the
  frame is encoded, not when the display shows it; over a window the two agree because of the pacing.

## Backport from NFS Underground 2 (2026-12-17, 0.2.1)

NFS Underground 2's port 0.2.0 took this port's engine, lifter, renderer, overlay and installer (its commit `ee454cb` is
this repo's `e5b7d5d`), and fixed or added things in them during its play tests. Those changes are this project's own code
and were applied here as they are; NFSU2's game-layer tools were written again in `nfsu1_steplock.c` with `NFSU1_` names.
Test route for everything below (throwaway HOMEs, one game at a time): the scripted Quick Race (Olympic City circuit, 4
racers) from boot, `NFSU1_SEED=1234ABCD`, `NFSU1_PAD_STEPS` with throttle, two steers and nitrous, `NFSU1_STEP_LOG`, 200 s;
step logs compared from race step 0 in every field before `|` except `in=`, `clk=`, `c60=`.

### Lifter: flag joins

**Cause** (NFSU2 PORTING section 32). When the paths into a conditional jump set the flags with different instructions
(`sub`/`cmp`, `test`/`cmp`, `xor`/`add`) or with compares of different widths, the lifter emitted `if (_flags)` on a
variable nothing assigns: the branch was never taken (a `setcc` there always gave 0).

**Fix** (`translator.py`, `lifter.py`, `__main__.py`; NFSU2 `4836d56`, `6413241`). Compares of different widths join as a
width-free marker read from each edge's own snapshot; other mixes give each path `_ezf`/`_ecf`/`_esf`/`_eof`/`_epf`
written at its end. A join that still has no answer prints `WARNING flag join` and is counted (`tools/relift.sh`).
Tests: `test_flag_join.py`, `test_flag_join_backedge.py`, `test_lifter_zero_test_merge.py` (updated) and
`test_flag_join_runtime.py` (compiles the lifted joins and checks 27 setter and condition cases against a model of the x86
flags). The recomp test folder: 471 pass, 11 fail, the same 11 as before the change (and as in NFSU2).

**What changes on this disc.** Relift: 13,016 functions, 36 stubs, 0 real code (as before), **no** join warning. The lifted C
differs in 3 functions and nowhere else, one join each; checked against the x86 listing:

| Function | Join | Before | Now | What it is (inferred from the code) |
|---|---|---|---|---|
| `sub_00045D90` | `jne 0x45EAC` after `cmp eax, 1` (the result of `sub_00044A00`) or `cmp byte [edi+0xC], 1` | never taken: `sub_00043A70(0xD, 1.0)` always called on that path | called only when the compare is equal | a one-time race-start step (guarded by byte `+0xD`) that picks cue `0x13`, `0x1B` or `0xD` for `[esi+4]`; this path is reached only when the sum of `[0x273760..0x27376C]` is above 1 or `[0x273785]` / `[0x265BC4]` is set (likely split screen or a special mode; not proven) |
| `sub_000837D0` | `setne` after `xor byte [esi+0xD4], 1` or `xor al, 1` (toggle of byte `+0xD4` or `+0xD5` of a 0x4C-byte item) | always 0: the pair of vectors at `+0xDC`/`+0xF4` was never negated | negated when the toggled flag is now 1 | event handler `sub_000852E0` (object `0x285218`, registered with `sub_001317A0` for event ids 9, 0xA, 0xB, 0xC, 0x22-0x25, 0x60): flips a pair of directions held in the frame of a car body (`[+0xCF8]`, position `+0x60`, rows `+0x90`). Which screen sends these events is not identified |
| `sub_001EF455` | `jne 0x1EF54D` after `test ah, 4` or `test edx, eax` | never taken: the other transfer buffer was always resubmitted | returns when the other buffer is already pending | the Xbox USB library (XPP): completion of one of two ping-pong transfers |

**Evidence.**
- Lift only (the same source, old against new lift; the new source also holds the tools below): step logs identical over
  4,557 race steps; pictures at race steps 300, 600, 1200, 2000 and 3000 byte-identical.
- A probe build (temporary prints in the three lifted joins, scratch only) ran boot, the profile prompt, the main menu,
  Customize Ride (Body > Front Bumper browser) and the Quick Race: **none of the three joins ran**. So this route,
  including the garage, does not change; what the fixed branches change elsewhere follows the x86 code above.
- Release build of this branch against 0.2.0 (`e5b7d5d`): identical over 4,319 race steps (30 fps) and over 9,267 race
  steps with the 60 fps tweak. `tools/smoke.sh` OK; ctest 23/23.

**Not proven:** the screens or modes that reach the three joins (split screen, the events of `0x285218`, USB transfer
timing on a real pad), Career shops and unlocks (no Career save was available for a scripted check; NFSU2's lock bug,
`sub_00146150`, has no counterpart among the changed functions here).

### Bloom + AO removed

**Seen.** With `NFSU2_AO=1` (Effects Bloom + AO) the AO view (`NFSU2_POST_DEBUG=1`, the same race, shots every 150 race
steps from 450 to 4200) shows hard, straight grey bands across flat road under the overpass (race step 2250) and along
the road and walls (3000), not tied to corners: the fault NFSU2 found (its PORTING section 33). AO is drawing only (step
logs with and without it identical over 4,256 race steps).

**Fix.** As in NFSU2: Effects is **Off / Bloom**, `apply_fx` always sets `NFSU2_AO=0`; the renderer keeps the pass for tests
(`NFSU2_AO=1` by hand, `tools/bench.sh fx_ao`). `migrate_settings` turns `NFSU2_EFFECTS=ssao` (and a 0.1.x `effects=ssao`)
into `bloom`. Tests: `nfsu1_table_test` (two choices; Bloom sets AO 0), `test_bloom_and_ao_becomes_bloom`.

### Proof and debug tools

`NFSU1_PAD_RECORD=<file>`, `NFSU1_PAD_REPLAY=<file>` (lines `game_step race_step <18 bytes of XINPUT_GAMEPAD hex>`; menus
by game step, a race by race step), `NFSU1_SHOTS=<stem>:<race steps>`, `NFSU1_FREEZE=<race step>` with
`NFSU1_DEBUG_CTL=<file>` (see the header of `nfsu1_steplock.c`). Engine side (`nv2a_pb_exec.c`, `mtl_render.m`): the
executor's frame replay while the game is held, the renderer's per-draw views and overrides, `nv2a_mtl_shot`, and NFSU2's
speed-blur switch (`nv2a_mtl_no_speed_blur`, 0 = the title's own; nothing sets it in this port). All off unless set; the
step logs above were taken with this source.

### The settings menu and the countdown (found, not changed)

NFSU2 made its menu pause the countdown. **Game facts** (pad-only, `NFSU1_PAD_REPLAY` with Start for 3 steps, resumed by
Start at race step 560): Start at race step 200 (the intro's fly-by) and at 330 (the countdown) both open the title's
pause menu ("Resume Race"); the random state stops and the green light moves from race step 391 to 701 and 626. So, unlike
NFSU2, NFSU1's title pauses in the intro too. The menu still sends no Start before the green light: the race clock is 0
then, and no signal was found that tells the title's own pause from a running intro (the random state stands still for
up to 95 steps on its own; a RAM diff of paused against running found no anchored flag). Without one, a press could close
a pause the player opened. Left as a known limit; the next step is to find the pause flag in the title's pause-menu code.

### Checked, not needed

- **HUD** (NFSU2 29.1, 29.2): this port moves the HUD per draw from the current picture shape (`nfsu1_hud_shift`), so a
  race built at 4:3 and switched to 16:9 in its intro has the HUD at the edges (shot at race step 1200, the same layout as
  a race started at 16:9). At 16:9 the lap panel sits 3.3 % and the minimap 2.7 % from the left edge, so NFSU2's extra 40
  would push them off the screen.
- **About and help texts at 960x720** (NFSU2 `e60f9f1`, `89fb059`): the About credits and the Resolution Scale help fit
  (overlay shots), so they are unchanged.
- **Disc reader** (NFSU2 `4181043`): `test_short_read_after_open` failed here too on Python 3.14 and 3.15; fixed the same way.
- **Installer** (NFSU2 `8f99ac0`, `cdf454e`, `9eef380`): applied; Swift tests 113/113.

## Play test of 0.2.1 (2026-12-17)

The owner played 0.2.1 with a pad (about 9 minutes: Quick Race circuits, a drift and a drag event, Career menus, the
settings menu) and recorded it. A frame review of the whole recording found no glitches: road shading under overpasses
is even (Bloom + AO is gone), the HUD sits at the screen edges, menus and the settings menu draw right.

Performance on the MacBook Pro M1 Pro with the 60 fps tweak, as the owner saw it on the FPS counter: 3x held 60 fps all
the time; 4x held 60 but dipped to about 50 fps with many lights or particles on screen, and the game slowed a little
with it (expected under the step lock). At 30 fps the bench already showed 6x holding (20 ms GPU) and 8x at 28 fps; the
owner expects 8x to feel fine at 30 fps (not measured again). Advice in the README and the Resolution Scale help: with
60 fps choose 3x, or 4x if short dips are fine; at 30 fps up to 6x. No game runs were made for this section.

## Backport from FlatOut (2026-12-19, 0.2.2)

The FlatOut / FlatOut 2 port ([flatout-xbox-port](https://github.com/sanyokkua/flatout-xbox-port), 0.1.0) took this repo's 0.2.0 engine and fixed shared
code while bringing up two other titles. Each fix below was brought over as its own commit (the message names the FlatOut
commit), with its tests. Kept as they were here: the `NFSU1_*`/`NFSU2_*` variable names (FlatOut renamed them to
`RECOMP_*`), the any-width flag-join marker of the 0.2.1 backport (FlatOut has a narrower one), the single-game installer
and tools. Not taken: FlatOut's game code (boot hooks, AC'97, its step lock, wide view, level of detail, race recorder),
the PVIDEO overlay (NFSU never writes the overlay registers: its movies are EA `.mad` drawn as textures) and the multi-game
installer layout.

**Proof method.** The seeded race route of the 0.2.1 backport (`NFSU1_SEED=1234ABCD`, `NFSU1_PAD_STEPS` driving a Quick
Race for 3,972 race steps, `NFSU1_STEP_LOG`) and `NFSU1_SHOTS` at race steps 300, 600, 1200, 2000 and 3000, every run in a
throwaway HOME on an APFS clone of the disc. 0.2.1 against itself: identical (the route is deterministic).

### Lifter and disassembler

| Fix (FlatOut commit) | What was wrong | NFSU |
|---|---|---|
| cpuid (2e391a0, fd0268b) | lifted as a no-op; high leaves gave garbage | answers as the Xbox's Pentium III |
| fcmovcc (807f09c, b2aa91e test) | dropped: st(0) kept its old value | 11 functions in the float min/max helpers (0x32070-0x32580, 0x183E30-0x184090) were cut at an fcmov and are whole now |
| x87 unordered compares, NaN (fd0268b) | fcom/fucom on NaN left ZF/PF/CF as for "less" | 5 functions read the new compare state |
| lahf after fcomi (e4c5114) | AH came from stale flags | 1 function (0x72200) |
| jump table slot 0 null (f801b16) | a table with an unused slot 0 holding 0 was not seen as a table | no change in the lifted code |
| comiss/ucomiss NaN (79c949e) | unordered did not set ZF, PF and CF | no NFSU function changed |
| lock xadd flags (fbf52d5) | ZF/SF came from the old value | 1 function (0x1DC240) |
| mov edi,edi before a switch table (378d402) | the padding was taken as a function start | part of the 72 false starts below |
| push ecx prologue (d6d8288), lone int3 (46c9dfb) | a function's `push ecx` start, or the int3 before it, was missed or split | part of the function-list change below |
| ZF join (4a4b84a) | a ZF test at a join re-read the register at the branch, not the result saved at the setter | 14 functions |
| fprem/fprem1/fxtract/fscale (29a746b, b890930) | fprem left C0-C3 unset; fxtract unlifted; fscale wrong for large exponents | 4 functions |
| two never-taken joins (1a68e60) | two join shapes compiled as never taken | no NFSU function had them |
| KPCR Irql / DpcRoutineActive (ad9566d) | one global for all threads | 9 functions; the 20 `[IRQLBUG]` warnings of every 0.2.1 run are gone (0 in every run) |
| fcmov carry (this repo, found in review) | a function whose fcmovb/nb/be/nbe read an `add`'s carry did not declare `_cf` and would not compile | none in NFSU; test added |

Relift: 13,016 functions became 12,944 (72 false starts gone: strings pushed as arguments, data and padding taken as
code), then 12,948 with the three seeds below and one function they reach; 36 stubs became 17 (9 mid-instruction, 8 padding), `stubcheck` 0 real
code, no flag-join warnings. 154 lifted functions changed text, 104 of them only in blank lines. Lifter tests: 554 pass;
the 11 failures of 0.2.1 are unchanged (they predate this work).

**New functions (seeds).** The new `immscan` scan for `push func; push "name"` pairs (c50e550, f1dfb44) found three EAGL
resource handlers the title registers by name and the disassembler never reached: 0x1717D0 (`EAGL::TAR`), 0x1735C0
(`EAGL::GeoPrimState`), 0x1765E0 (`Model`). They are seeded; before, the registered pointer led to no lifted code
(an indirect call to it would have missed the dispatch). Lifting them also reached a fourth new function, 0x175870, so
the count rose by 4. None was seen running in the checked route.

**Race and picture.** The lifter build, the seeded build and the final build each drove the seeded route: **identical to
0.2.1 for all 3,972 race steps** at 30 fps, and identical for 9,290 steps with the 60 fps tweak against 0.2.1 with the
tweak. The five `NFSU1_SHOTS` pictures of the final build are byte-identical to 0.2.1's. So no lifter change altered
the race; the changed functions (min/max helpers, x87 compares, KPCR) either did not run in it or gave the same results
on its data.

### Kernel and runtime

Thread objects for `GetExitCodeThread` (98e0bde, 2572e2b), setjmp buffers of returned frames (58d5f22), `MEM_COMMIT`
widened to the Mac's 16 KB pages (3d243a0), `PhyGetLinkState` reports no link so the title sees no network (0b19dc7),
file buffers in extended memory (7ac0910), a physical-address tag on heap memory so the APU reads the title's buffers and
not the arena (1c2025f), a refused dashboard launch returns to the title with `ERROR_GEN_FAILURE` (dbf9017, 663da0b), the
IRQL holders named when a GPU trap stalls (e745c02). NFSU has no Xbox Live mode; the network and dashboard paths were
not reached in the checked routes. Kernel tests pass (ctest 25/25).

### Renderer

Viewport scale/offset write transform constants 58/59 (aa610ad), the colour clear in the surface's own format (96a62fa),
a render target the title overwrites with a texture upload is dropped as a target (f6e23ea), debug tools (draw probe,
combiner dump, `RECOMP_SHOT_PRESENTED`, `RECOMP_APU_TRACE` count). Race pictures identical (above); menus and movies
looked as before in the smoke and overlay runs.

**Scan-out gamma ramp.** FlatOut applies the title's DAC palette at present. NFSU loads it through 0x1D950E (thiscall,
one stack argument), now hooked; the hook logs the first 8 loads (`[nfsu1] DAC palette`). In boot, menus and the race
NFSU loads only identity ramps (6 loads), so the picture does not change.

### Sound (APU)

| Fix (FlatOut commit) | NFSU |
|---|---|
| loop end off by one (fbb6078) | a looping voice played its last sample once per lap too few; test `apu_loop_end` |
| clock gap (cab8905) | a short gap in the host's sample counter stops the APU clock instead of dropping frames |
| limiter linear to 80 % (3bccfce) | was a -6 dBFS tanh over the whole mix |
| volume ramp per 32-sample frame, Hermite resampler, review fixes (f110262, 4f9f42a) | smoother volume changes and pitch; the voice position (CBO) the title reads is the same as before at pitch 0.5, 1 and 1.7 (checked in `apu_loop_end`); output is 2 samples later |
| stereo downmix (9b02b21) | no dry I3DL2 bin; 3D bins at the crosstalk canceller's level; LFE **kept** (below) |
| `RECOMP_APU_BIN_STATS=1` (diagnostic) | every 5 s: each busy bin's level and the folded output; each voice's routes when they change |

**LFE.** FlatOut drops the LFE bin from the stereo fold (the Xbox's stereo output does). NFSU's mixer routes three mono
voices (v0E6, v0EC, v0F2) to LFE **alone**, in the intro and attract movies: with the pad pressing START, LFE has sound
only in the first 20 s (-44 to -37 dBFS); with no input it carries sound in 9 of 13 windows of 65 s of movies (-26 to
-56 dBFS). Dropping it would lose those sounds, so NFSU keeps LFE at -3 dB to both sides
(`mcpx_apu_set_lfe_gain(0.707)` in `nfsu1_main.c`). NFSU sets the HRTF submix bins but sends nothing to the 3D bins or
bin 10, so those two changes do not touch it. Menus and the race use bins 0, 1, 2 (centre: engine and speech), 4 and 5.

**Levels before and after** (`RECOMP_AUDIO_DUMP`, the same seeded route, 195 s, 16-bit output):

| Seconds | 0.2.1 RMS / peak | 0.2.2 RMS / peak |
|---|---|---|
| 0-20 (boot, movies) | -27.8 dBFS / 12034 | -27.2 / 16682 |
| 20-45 (menus) | -21.3 / 12324 | -20.8 / 15568 |
| 45-60 (race start) | -22.0 / 12927 | -22.0 / 18840 |
| 60-100 (race) | -20.9 / 13711 | -20.2 / 25657 |
| 100-140 | -18.8 / 13486 | -18.0 / 21196 |
| 140-190 | -17.8 / 14186 | -16.9 / 28898 |

0.2.1's peaks sat just under its limiter's ceiling (16384, -6 dBFS): the loud race was squashed. Now peaks pass up to
about -1 dBFS (race peaks 3.3-6.2 dB higher; above 80 % of full scale the limiter still compresses) and the race is
0.7-0.9 dB louder on average (RMS); the quiet parts are the same. Nothing reached full scale
(highest peak 28898 of 32767; under 0.01 % of the folded samples above 0.8 in `RECOMP_APU_BIN_STATS`). Heard by a
person: **not yet**.

### Settings menu and installer

The menu has three zones (sections, rows, the Exit Game / Close Menu bar) with a frame on the active one: LB (Q) jumps
to the sections, RB (E) to Close Menu, B goes up one level and closes from the sections; the mouse pointer shows only
while the menu is open (53b2c39 .. 7d46111). Checked in the game with `NFSU1_OVERLAY_SCRIPT` shots: open (sections),
accept (rows), down, RB (bar on Close Menu), LB (sections), B (closed); `nfsu1_table_test` now focuses the rows zone
before it walks the rows. Installer: the footer says how to get the Command Line Tools; Stop's SIGKILL runs on its own
thread (Swift tests 113/113). `tools/publish_check.sh` reads git's list NUL-separated, matches extensions in any case
and fails when git fails; `tools/stubcheck.py` gained FlatOut's alias, table and data classes.

### Not verified

Sound heard by a person; a full Career; the network and dashboard paths (not reached); the three seeded EAGL handlers
running; FlatOut's later review notes on shared code that apply here too and were not changed (FPREM quotient bits when
the division rounds up, an fprem between fcomi and its branch, the gamma generation counter read without a lock,
direction repeat kept across a zone jump in the menu).

## Backport from Harry Potter and the Sorcerer's Stone (2026-12-21, 0.2.4)

The HP1 Xbox port ([hp1-xbox-port](https://github.com/sanyokkua/hp1-xbox-port), main at a801108) took this engine family
and fixed shared code during its play tests: a lifter and runtime audit, its stutters and its lake. Each change was
brought over as its own commit with its tests (cherry-picked where the files matched, by hand where NFSU's older code
differs). Not taken: HP1's game code and HP1-only docs, and the fixes for code NFSU does not have: the render-target
view cache and its `RECOMP_PB_CLEAR_LATCH` switch (NFSU's renderer has no alpha-1 view cache or clear latch), the DPC
busy count (NFSU's kernel has no `xbox_Nv2aDpcBusy`), the APU fast-forward throttle, HP1's window/display code and its
`RECOMP_MTL_BUMP_LOG` dev log.

**Proof method.** As in the FlatOut backport: the seeded Quick Race route (`NFSU1_SEED=1234ABCD`, `NFSU1_PAD_STEPS`,
`NFSU1_STEP_LOG`, 200 s, every run in a throwaway HOME on an APFS clone of the disc), step logs compared from green step
0 in every field before `|` except `in=`, `clk=`, `c60=`; `NFSU1_SHOTS` at race steps 300, 600, 1200, 2000 and 3000.

### Lifter (audit)

div/idiv read the divisor before writing and divide at 8 and 16 bits; a zero divisor or a quotient overflow calls
`recomp_div_fault` (here in `nfsu1_hooks.c`: reported at the 1st, 10th and 100th hit of a site, `RECOMP_UNIMPL_TRAP`
stops) instead of crashing the host; a shift or rotate by CL whose count masks to 0 changes nothing (x86), CF of rol/ror
and shifts, one-operand mul/imul at byte width, movsx from bp/sp, CF/OF liveness of mul/imul/rol/ror across jumps.
Relift of the same disc: 12,948 functions (unchanged); against master 9,485 changed lines once the register-block
`#undef/#define` lines are left out: 642 CL-shift guards, 230 div/idiv sites (153 idiv, 77 div, all 32-bit), imul
multiplying unsigned (same low half), rol/ror/shift CF. Lifter tests 595 passed, 0 failed (0.2.3: 555 passed, 11 failed;
the 11 were fixed upstream).

### Guest registers in one block

The guest registers (`g_eax` .. `g_esp`, `g_seh_ebp`, the x87 control state, `fs` base) are one thread-local struct
`RecompCpu g_recomp_cpu` (`recomp_cpu.h`); the old names are macros, so a function does one thread-local access instead
of one per register. Code that declared `extern RECOMP_TLS uint32_t g_*` was changed (`nfsu1_main.c`, `nfsu1_hooks.c`).
The initial values are NFSU's old ones (`fs` base `XBOX_TIB_MAIN`, FPU control 0x037F, `fp_cc` 0x4000).
`tools/build_release.sh` lifts again when `engine/gen` holds the old register model or a lift that stopped half way; the
installer's `gen/.done` now holds the digest of the register headers, so a Rebuild after updating lifts again.

### Kernel and runtime

KeTickCount only moves forward and its first sample is taken also near the 32-bit wrap; the GPU semaphore word is
written only where guest memory is mapped, atomically, by `memcpy`; the APU's pause flags atomic and its idle thread
re-checks every 10 ms; `GlobalMemoryStatusEx` drops its host-port reference (a Mach port leak); the overlay closes a
second SDL open of a pad; `nv2a_vsh`'s culling fast form only takes constant indices in range; the pad replay loader
checks every row (`nfsu1_pad_row`, unit-tested) and turns the replay off on a bad row instead of reading past it.

### Stutter fixes

DPCs queued by an ISR off the timer thread run when the ISR returns; the OHCI controller runs a pass at once when the
driver fills a list, retries a stuck pass and owes the periodic list per tick; NtSetEvent hands the guest lock to the
woken thread until the event's satisfied-wait count moves; cancellation is off only around the guest-lock wait; the
kernel dispatcher reads the clock every 256th call. `RECOMP_HITCH_PROF=<file>` (off by default) and
`tools/hitch_report.py` (with a test) sample every thread while a flip is late.

### Renderer (HP1's lake)

PROJECT3D texture stages divide by q, BUMPENVMAP and BUMPENVMAP_LUMINANCE stages perturb the next stage's coordinates,
and textures whose filter word marks signed channels are uploaded as RGBA16Float (signed). NFSU's renderer is older than
HP1's (no texgen mask or fog unit), so this was ported by hand (`mtl_translate.c`, `mtl_render.m`, `mtl_util.c`) with
HP1's tests (test_mtl_translate 209 checks, test_mtl_util 50, 0 failures). **NFSU does not use any of it**: a temporary
counting build (not committed) over the seeded route counted 22 million texture-stage set-ups with 0 PROJECT3D (mode 2)
stages, 0 bump or bump-luminance stages and 0 textures with signed channels. So the change cannot alter NFSU's picture;
the race pictures below confirm it.

### Review (Codex, gpt-6.2-sol) and what was changed

Fixed: the event hand-off's waiter and wake counts take a reference on the event (a close could free it while the setter
polled with the guest lock let go); the semaphore span check caps the tiled window at the size the view is mapped; a
signed cube texture records its signed channels for a bump stage; the two build paths above lift again after a half-way
or older lift. Not changed (shared with HP1, reported upstream, no effect seen here): a CL shift whose count masks to 0
still lets the next branch read that shift's flags (as before this backport: the old unguarded shift did the same); the
bump stage reaches the older texture decoder, which has no V8U8/G8B8/X8L8V8U8 cases (unused in NFSU, above); KeTickCount
publication of 0 at the wrap looks unset; the hitch profiler can join two normal frames into one hitch; the replay
loader does not check that steps rise (files come from the recorder, in order).

### Evidence (2026-12-21, M1 Pro; other ports' runs on the machine at the same time)

- **Race**: six branch runs at 30 fps against master: **identical up to green step 4035** (the last step both 200 s runs
  reached; 3905 in one shorter run); two at 60 fps with the tweak: identical up to green steps 5531 and 5048 (master against master: 4994).
- **Pictures**: the five race shots byte-identical at 30 fps. At 60 fps the step-300 shot differs from master by 644 and
  856 pixels (largest channel difference 2); two master runs differ the same way (975 pixels, 2), so it is run-to-run,
  not the change; the other four are byte-identical.
- **Tests**: ctest 25/25, lifter 595 passed, `nfsu1_logic_test` (with `test_pad_row`), repo Python tests 7/7,
  `publish_check` PASS. Smoke 75 s: clean exit, menus drawn; `[UNIMPL]` lines the same as master (50).
- **Frame times** (game lock, master and branch alternated, flips after the first 300, 200 s seeded race):

  | run | flips >= 50 ms | >= 100 ms | p99 ms | p99.9 ms | max ms |
  |---|---|---|---|---|---|
  | master 1 / 2 | 15 / 11 | 2 / 0 | 33.8 / 33.7 | 72.1 / 73.2 | 120.3 / 83.5 |
  | master 3 / 4 | 5 / 5 | 0 / 0 | 33.5 / 33.9 | 33.9 / 34.4 | 80.3 / 67.6 |
  | branch 3 / 4 | 6 / 5 | 1 / 0 | 33.6 / 33.6 | 34.4 / 33.8 | 504.4 / 73.0 |

  The five 63-80 ms flips of every run are the `NFSU1_SHOTS` captures (a 3413x1920 BMP written at each). The 504 ms flip
  of branch run 3 is a single one; run 4 has none. NFSU had no stutter of its own in this route, so the stutter fixes
  show no gain here; they do not cost either. Branch runs 1 and 2 had `RECOMP_HITCH_PROF` on (143 and 48 flips >= 50
  ms): at 30 fps every 33 ms frame passes the profiler's 25 ms threshold, so it samples on every frame and makes its own
  hitches. Use it at 60 fps, or read its numbers knowing that.

### Not verified

A person playing this build; the bump and signed-texture paths in NFSU (never used); the div fault path (no zero divisor
in the route: no `recomp_div_fault` line); the replay loader with a recorded file (the route uses `NFSU1_PAD_STEPS`).

## Overlay and installer from the HP1 port (2026-12-21, 0.2.4)

The HP1 Xbox port (main at 39ef497) is the reference for the overlay and installer every Xbox port shares (its
PORTING 3v). Brought over: the kit's `overlay/` as it is there (byte-identical), its installer sources and tests, and
the host parts; NFSU keeps its own rows, names, ids, icon, bundle ids (`io.github.sanyokkua.nfsu1`, the installer
`.installer`) and player folder (`~/Library/Application Support/NFS Underground`), so the new app replaces the old one.

**Mouse pointer over the game.** HP1's owner video showed a still pointer over the game after the start and after full
screen: SDL2 hides it with cursor rects, which AppKit applies only on a mouse event. NFSU had the same code. Now the SDL
adapter calls the host hook `overlay_host_cursor(shown)` when the pointer's state changes and again, while hidden, after
`SDL_WINDOWEVENT_FOCUS_GAINED`, `SIZE_CHANGED` or `SHOWN`; the Mac host answers with `[NSCursor setHiddenUntilMouseMoves:]`
(`apple_cursor_show`, `apple_window.m`). Proof: `sdl2_key_test` (now in ctest) checks the calls in order; in the game,
full screen on the 3456×2234 panel with a still mouse, `screencapture -C` at 8, 16, 25, 31, 37 and 44 s with the menu
opened at 22 and 34 s and closed at 28 and 40 s: the pointer is in the 25 and 37 s pictures only. The same check with
master (0.2.3 code) also showed no pointer at 8 and 16 s at that mouse position, so the bug itself was not reproduced
here (HP1's was, in the owner's recording); a window with a still mouse and Cmd+Tab back were not captured.

**Resolution Scale.** Each choice names its size and tier, from the measured base: a 1x frame is 640×480 (frame dump,
Square Pixels off) and 853×480 with Square Pixels on at 16:9 (the renderer widens the columns to the picture's shape,
`nv2a_post.m`), so the labels follow Square Pixels and the renderer's live picture shape; tiers go by lines (480 per
step). NFSU keeps its ten steps (1x, 1.5x, 2x, 2.5x, 3x, 4x to 8x), so the kit's whole-step helpers
(`resolution_scale.h`) give the tier names and the picture's lines, and the steps, best step and help are done in
`nfsu1_options.cpp` with the same wording as `scale_help`. First run: the row was a fixed 4x (`nfsu1_options_game.c`
`DEFAULT_SCALE_CHOICE 5` on Metal); now, when `nfsu1x_options.txt` holds no `scale=`, the game asks
`nfsu1_scale_first_run()` for the smallest step that fills the display's lines at the saved Picture (16:9 by default),
capped at `GAME_SCALE_SMOOTH_MAX` (engine/CMakeLists.txt, 7x), 2x when the display is unknown. A saved `scale=` wins
(the game only writes one once the player picks a step, as before), `RECOMP_GL_SCALE` still shows its nearest step, and
Reset all goes to the display's step at the default Picture. The host reads the display's native pixels before the
settings and once a second. With the 60 fps tweak on, the help names the 60 fps cap (`GAME_SCALE_SMOOTH_MAX_60`, 2x).

**The cap** (settings-audit section 9): the seeded race (200 s, full screen, 3456×2234, defaults otherwise) at each step.

| Rate | Step | Runs | p99 ms | slowest second (frames) | Result |
|---|---|---|---|---|---|
| 30 (default) | 4x, 6x | 1 each | 33.7, 33.7 | 30, 30 | holds |
| 30 | 5x | 2 | 33.7; 60.2 (other work on the Mac) | 29; 15 | holds (the repeat) |
| 30 | 7x | 2 | 33.5; 33.7 | 30; 30 | holds: `GAME_SCALE_SMOOTH_MAX` = 7 |
| 30 | 8x | 3 | 33.5; 68.0; 33.8 | 22; 11; 22 | drops |
| 60 (tweak) | 2x | 2 | 17.2; 17.2 | 56; 18 (one 1 s frame) | p99 holds, one late frame per run: `GAME_SCALE_SMOOTH_MAX_60` = 2 (see below) |
| 60 | 2.5x | 1 | 20.0 | 45 | drops |
| 60 | 3x, 4x | 3 each | 17.2 to 28.1 | 28 to 52 | drops (seconds at about 30 fps) |

The rule at 30 fps is HP1's scaled to the rate (p99 ≤ 35 ms, no second under 28.5 frames); at 60 fps HP1's own (17.5 ms,
57). Runs started at 40 % CPU idle or more, under the shared game lock, on a Mac shared with other ports' work: the
single bad runs (5x 60.2 ms) are counted as noise only where a repeat held. The race window is green step 300 to the
race's last step (about 130 s), frames from `RECOMP_FRAME_CSV`. Strictly, 2x misses the "no second under 57" rule too (56 and 18: one late frame of 47 ms and one of 1010 ms, likely another process; p99 held), so 2x is the best measured 60 fps step, not a clean pass; 1x was not run.

**Window title**: "NFS Underground" (was "NV2A (Metal)"). **Notch**: `RECOMP_NOTCH` as in the other Xbox ports;
`NFSU2_NOTCH` still read.

**Installer.** HP1's Swift sources and tests (schema 2 `games[]`, multi-game list, `<PREFIX>_GAME` headless, `not_ready`
answers, Remove also clears `cache/`), `installer.json` schema 2 with one game `nfsu1`, the probe's `game_id`,
`install_steps.sh` refusing a disc that now holds another game (`PORT_GAME`). The consistency report's note that
`install_steps.sh` still names `NFSU2_*` keys: checked, those are right (this port's settings.ini keys keep the NFSU2
names of the shared glue); a test now checks every name against the menu's table. Not taken: HP1's `games/<id>/`
kit layout, `migrate_settings.py` and `migrate_old_layout` (NFSU's own 0.1.x migration stays; 0.2.3's keys and files
are those of 0.2.4, so an upgrade needs none).

**Evidence (2026-12-21, M1 Pro, other ports' runs on the machine).**
- ctest 27/27 (`resolution_scale_test`, `sdl2_key_test`, `nfsu1_table` with the first-run, saved-Picture, label, Square
  Pixels and help checks, `nfsu1_options` with the saved-scale and first-run checks), installer Swift tests 136/136, repo
  Python tests, `publish_check` PASS.
- Seeded race (`NFSU1_SEED=1234ABCD`, `NFSU1_PAD_STEPS`, 200 s): master at its default 4x against the branch at its
  first-run step on this display (5x before the cap; the scale never touches the simulation): identical for 4180 green
  steps at 30 fps and 7764 with the 60 fps tweak.
- Installer from the DMG, headless, throwaway HOMEs: a clean install (exit 0, app 0.2.4, bundle id unchanged; its first
  run picked the display's step) and an upgrade: 0.2.3 installed from the released DMG, settings changed (Gamma Warm,
  Volume 70, Picture 4:3, a key, `scale=250`, `aniso=8`, reflections off) and a save file added, then Rebuild with 0.2.4:
  every file of `saves/` and `player/` byte-identical, and the game started with 2.5x, Aniso 8x, Gamma Warm.
- Codex review (gpt-6.2-sol): see "Review" below.

### Review (Codex, gpt-6.2-sol, 2026-12-21)

- The caps were 0 (placeholders): set from the measurement above (7, 2).
- The first-run step ignored a saved Picture and Reset used a default computed once: fixed, `nfsu1_scale_first_run()`
  reads the saved Picture and the row's default is recomputed each frame (`scale_row_update`).
- The labels' width did not follow the renderer's live picture shape and `NFSU2_SQUARE`: fixed, the width uses
  `xbox_video_aspect()` and the env override as `nv2a_post.m` does.
- Not changed here: HP1's multi-game installer checks overlapping game ids case-sensitively (shared code, NFSU has one
  game; reported to the kit), and `[NSCursor setHiddenUntilMouseMoves:]` can hide the pointer while it is over another
  display in a windowed launch (same as HP1; a known limit).
- Second pass on the final diff: the help said 8x "fills" a display taller than 3840 lines (fixed: "8x (the highest
  step) for its N lines", tested); the Watch out text was cut in very narrow windows (shortened); the README overstated
  the 60 fps and 5x runs (reworded to the table). Not changed: with Picture "Screen" the advice uses the window's display
  while the renderer's shape uses the main display (a known issue in the README).

## HP1 engine review and shared UX fixes (2026-12-21, 0.2.4)

The HP1 Xbox port fixed the open findings of several engine reviews (its PORTING 3w, range 39ef497..13068b2) and the
shared overlay and installer problems found by the FlatOut sync (its 3x, 13068b2..f35becf). Taken here, branch
`backport/hp1-3w-3x`: by `git apply` where NFSU's files matched HP1's, by hand where they differ.

| HP1 item (commits) | NFSU | What was done |
|---|---|---|
| Lifter: CL shift/rotate that masks to 0 keeps the previous flags (d4e139e, 4d11a83) | taken, by hand | NFSU's lifter is older (no flag hand-off across calls): `_flags_read_after`, `_shift_zero_sites` (only in-function readers: jcc/setcc/cmovcc, lahf, adc/sbb/rcl/rcr, pushf, rep compares; after an inc/dec only CF), `_shift_zero_keep` and the counts, HP1's `test_shift_zero_flags.py` unchanged (4 of 5 fail with the sites switched off). Relift of the same disc: byte-identical to master's lift, 0 sites |
| KeTickCount forward-only, 64-bit (4715e5b, 645c804) | taken | `ke_tick.h` is HP1's file; the tests (wrap through 0, stale samples, two writers across the wrap) in `test_kernel_parts` |
| KeTickCount wrap (dcc6dfd) | already there | NFSU's `ke_tick.h` was HP1's file at 39ef497, which has it; now replaced by the 64-bit version |
| Guest span RAM start (cfa8702) | taken | `GUEST_RAM_FIRST`, `guest_layout_windows`, test |
| Wake hand-off (49c5d3e) | taken | the set sequence in `win32_compat.c`, `test_wakes` |
| Step-lock pad row check (3f42751) | already there | NFSU's own `nfsu1_pad_row` already refused text after the fields, also after a CR; two tests added (junk after a CR, a CRLF row) |
| Hitch profiler limits per flip period (511f17b, fa199c3) | taken | `hc_hitch_limits`, `hc_hitch_next`; the host limit is NFSU's `NFSU2_FPS_LIMIT` (HP1 reads `RECOMP_FPS_LIMIT`, which NFSU does not have; found by the review) |
| Texture decoders 0x3A/0x3B/0x3C, G8B8, R6G5B5 (b1502e6, 3dad5d5) | taken | `nv2a_texel.h` is HP1's file; NFSU's texel switch was HP1's, so the move applied as it is; test in `test_kernel_parts` |
| Signed-channel log (a9b5d0b) | taken | `[MTL] signed channels ... read unsigned` (render targets after the no-reader return, DXT, large, cube faces); none in the runs below |
| settings.ini stores only changed rows (f97a7ed, 74210e3, af9a10c) | taken | `overlay/` is HP1's at f35becf (byte-identical). NFSU's Resolution Scale has no settings.ini key (the game keeps it in `nfsu1x_options.txt` once chosen), so its first-run step was not frozen here; the other rows now follow their defaults too. Table test: two starts with nothing changed write no row and never set the game's scale; it fails with master's overlay |
| FlatOut step-list functions (f90e3be) | taken (unused) | in `resolution_scale.cpp`; NFSU keeps its own percent-step code in `nfsu1_options.cpp`, which already gives the same sizes |
| Scale labels with shape + square-pixel width (e788785) | already there | NFSU's labels already widen the columns as `nv2a_post_surface_dims` does, from the renderer's live shape and `NFSU2_SQUARE` (0.2.4 review, `nfsu1_table` checks 853 and 1707 columns at 16:9); same rounding (to the nearest pixel) |
| Pointer hidden only over the game content (5e114a7) | taken | `apple_cursor_over_game()` in `apple_window.m` |
| Installer: Finish is whole, no Stop in the last step (a5017ec, 6f8612e, af9a10c) | taken | the Swift sources, tests and `fake_swap_steps.sh` are HP1's |
| `install_steps.sh` game_running guard, signals ignored through Finish (5983904) | taken, by hand | NFSU's script is its own (bash settings migration, no `games/<id>/`): `game_running`, `wait_for_game` (end of App), refusals in Disc and Finish with "Quit NFS Underground first", TERM/INT ignored from the first line of Finish to the end; HP1's tests adapted (9 fail against the old script) |
| `migrate_settings` retry test (3ee53ae) | not applicable | NFSU has no `migrate_settings.py`; its bash migration rewrites the file in one `mv` and is safe to run again (existing tests) |
| Lake ripple map, HP1 docs | not applicable | HP1's game |

**The APU wall clock (the Chamber of Secrets finding).** In CoS the APU runs on the host's wall clock, the game's sound
emitters poll their sounds' end once a pass, and a slow host made a sound end some passes earlier: replays split under
load (hpcos b484f27, 3a1c2c6 lock the APU to the presents in proof runs). NFSU's APU is the same wall-clock design
(`apu_core.c`), so the seeded race was run with every core kept busy (`yes > /dev/null`) for part of the run:
| Run (branch build) | Load | Host lateness | Against the quiet run |
|---|---|---|---|
| 30 fps | every core busy (10 × `yes`) from 60 to 180 s | 193 step gaps over 50 ms (quiet: 95), up to 107 dropped vblanks | identical, 4115 race steps |
| 30 fps, master build | the same | | identical to master's quiet run (3664) and to the branch's (4170) |
| 30 fps + `NFSU1_STALL=1000:3000` | 2 × the cores (20 × `yes`) from 60 to 180 s, a 3 s stall after green step 1000 | 332 gaps over 50 ms, one of 3.03 s | identical, 4050 race steps |
| 60 fps tweak | 2 × the cores from 60 to 180 s | 608 step gaps over 33 ms (quiet: 62) | identical, 6730 race steps (also to master's quiet 60 fps run) |
So NFSU's race state does not depend on the APU's timing (the race reads no sound state that decides anything), and
the CoS lock is not ported (NFSU's APU has no fast-forward clock to lock to, and nothing to fix).

**Evidence (2026-12-21, M1 Pro, other ports' sessions on the Mac at the same time).**
- Determinism: the seeded race (`NFSU1_SEED=1234ABCD`, menus by `RECOMP_PAD_SCRIPT`, the race by `NFSU1_PAD_STEPS`,
  `NFSU1_STEP_LOG`, 200 s, throwaway HOME on an APFS clone of the disc, under the shared game lock), master (76adbc5)
  against the branch, compared from green step 0 in every field before `|` except `in=`, `clk=`, `c60=`: identical for
  3664 race steps at 30 fps and 8329 with the 60 fps tweak; `NFSU1_SHOTS` at race steps 300, 600, 1200, 2000 and 3000
  byte-identical at 30 fps. No `[DIV]`, signed-channel or shift-zero line in any run.
- ctest 27/27 (new: `kernel_parts` KeTick wrap/threads, guest layout windows, texel decoders; `win32_compat` wakes;
  `host_calc` hitch; `nfsu1_logic` CR rows; `nfsu1_table` untouched rows); overlay `compile_check.sh` (overlay_core,
  resolution_scale 141 checks, example table 498, sdl2_key); installer Swift tests 143/143; repo Python tests 115;
  lifter suite 600 passed (`test_shift_zero_flags.py` 5); fresh relift byte-identical to master's lift.
- `tools/smoke.sh` 75 s: OK (menu frames looked at: the main menu and its profile prompt drawn correctly).
- DMG `NFS-Underground-0.2.4.dmg` (5.8 MB), `tests/dmg_no_game_code.sh` PASS; a headless install from it into a throwaway
  HOME: exit 0 in 181 s; two starts with nothing changed (45 s each): both chose the display's step (5x on 3456×2234),
  `settings.ini` holds only its title line after each, and `nfsu1x_options.txt` was never written.
- `tools/publish_check.sh` PASS.

**Review (Codex, gpt-6.2-sol, high) of the diff.** Fixed: the hitch profiler read HP1's `RECOMP_FPS_LIMIT` (now
`NFSU2_FPS_LIMIT`); the table test could take a real player folder from `NFSU1_PLAYER_DIR` and remove its settings.ini
(now unset). Not changed here, all in code shared with HP1 and recorded for it: the game can still be started in the
moment between Finish's check and the swap, and the new app is launchable before the saves and settings have moved
(HP1's "Left" list); a legacy (0.1.x) upgrade whose record write fails after the swap may report a rollback (a full disk at that moment; not
reproduced); `settings_save` re-reads the row table
(the same pointer) while the menu draws, and NFSU's `overlay_game_rows` writes the scale row's default that
`scale_row_update` also writes (the same value, from the same inputs); the shift-zero keep does not cover PF (`jp`/`jnp`
after a CL shift lifts to the `_flags` fallback, as before), and a setter whose condition carries a comment is counted as
a miss (a warning, never a wrong value): 0 sites in NFSU's lift either way; the hitch limits are computed once (a live
60 fps switch keeps the old ones; diagnostic only).

### Not verified

- The pointer over the menu bar in a window and the installer's greyed Stop in Finish were not looked at on screen (code
  and HP1's tests only); the running-game refusal was checked by the script tests, not with the real game.
- The loaded runs used `yes` processes; other kinds of host pressure (memory, GPU, disk) were not tried. The Mac also had
  other ports' sessions running.
- Whether NFSU uploads any texture of the newly decoded formats (0x3A-0x3C, G8B8, R6G5B5) was not counted; the race
  pictures are byte-identical, so the checked route does not.
