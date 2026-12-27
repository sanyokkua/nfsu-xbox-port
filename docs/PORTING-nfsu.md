# Porting log: Need for Speed: Underground (Xbox)

**Version 0.2.6, 2026-12-27. State: released, playable.** Quick Race circuits, a drift event and a drag event were played with a
controller; Career was not played to its end.

This page keeps the problems of this port that still matter for its code: the cause, the fix, the evidence, the lesson. How the port
works: [Architecture](architecture.md). Facts about the game: [game notes](games/nfsu.md).

**How to read the numbers.** Each was measured when its fix was made, on a MacBook Pro M1 Pro, mostly with other programs running. Read a
frame time as a rough figure unless the text says more.

**The proof route.** Most sections use one scripted race. It is a Quick Race (Olympic Square, 4 racers) with
`NFSU1_SEED=1234ABCD`, the race driven by `NFSU1_PAD_STEPS`, and each step written by `NFSU1_STEP_LOG`. Two builds are "identical" when
every field before `|` is equal from the green light on: all cars, the race clock, the step, the random state. The fields `in=`, `clk=`
and `c60=` are left out where the menu time differs. Every run has a throwaway `HOME`. The race of 0.2.6 is identical to the race of 0.2.5
over 2,459 steps.

## Where the code comes from

| Part | Where | Origin |
|---|---|---|
| Shared code | `engine/`, `overlay/`, `installer/`, `mac/`, `tools/`, `tests/`, `games/common/` | the porting kit; `kit.lock` names the kit commit and every file, `tools/kit_check.py` compares them |
| Lifter and part of the runtime | `engine/xboxrecomp/` | xboxrecomp by sp00nz (MIT), with the kit's changes |
| Audio chip | `engine/xboxrecomp/src/apu/` | xemu (LGPL-2.1-or-later); shipped as object files and linked on the player's Mac, so it can be replaced |
| The game's own part | `games/nfsu/` | this project (MIT) |

Code inherited from other ports was written again from descriptions of what it does. Reading and writing were kept apart; only the fact
sheets passed between them. The project is MIT, except xemu's files. All licences: [NOTICE](../NOTICE) and
[THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).

## 1. The disc

- The program is `default.xbe`: title id `0x45410047`, XDK 5558, entry `0x164356`, `.text` of 1,819,996 bytes.
- **The hash of the whole file does not identify the disc.** Tools that make disc images can change `.text`. In the image used here, `.text`
  does not match its own stored digest, while all ten stored section digests match the known release.
- So `mac/xbe_check.py` compares the title id, each section's size and stored digest, and the data of every section but `.text`. For
  `.text` it only reports whether it is pristine or patched. Another title or another build is refused.

## 2. Lift and build

`tools/relift.sh nfsu` finds the program's functions, writes each as C, checks the stubs and builds.

- 12,948 functions, 90 seeds in `games/nfsu/seed_functions.json`, 54 C files.
- 17 call targets have an empty stub. `tools/stubcheck.py` finds no real code among them: 9 lie inside an instruction, 8 in padding.
- `tools/switchaudit.py` finds no jump table that the lifter missed.
- The lift prints 26 `WARNING flag join` lines. Each is an entry that no lifted code hands flags to, probably an alias or data read as
  code. None was looked at one by one.

## 3b. Lifter: x87 80-bit operands

**Cause.** `fld xword ptr [m80]` must read 80 bits. Read as a 4-byte float it gives a wrong constant: the C runtime's `asin` and `acos`
load π/2 that way for |x| = 1 and got about 0. In Harry Potter and the Chamber of Secrets this turned the player by 90 degrees.

**Fix.** The lifter emits `recomp_ld_f80` and `recomp_st_f80` (`recomp_types.h`), with a unit test. This game has 12 such loads and no
80-bit store.

## 3c. Controller and file rules shared with the Chamber of Secrets port

- **LB is White, RB is Black** (L1, R1 on a PlayStation controller), for every way a controller is read.
- **Short presses.** SDL's button events between two reads are kept (`RECOMP_PAD_LATCH=0` turns this off) and held for
  `RECOMP_PAD_MIN_READS` reads. A press shorter than a game step is not lost. `RECOMP_PAD_SCRIPT` does not go through SDL, so scripted runs
  do not test this.
- **Texture border colour.** The shader returns the stage's border colour outside [0, 1]. The log line `[metal] border addressing` names each
  use. This game showed none in a race.

## 3d. Missed functions and runtime lifetime rules

**Empty stubs that are real code.** A direct call or jump target that the disassembler did not find as a function gets an empty body. If the
target is real code, the work never runs and the stack is wrong afterwards. A shared exit (`pop edi; pop esi; ret`) is a typical case.
`tools/stubcheck.py` sorts every stub:

| Class | Meaning | What to do |
|---|---|---|
| `BOUNDARY`, `code` | an instruction start in a code section | seed it: `tools/relift.sh` and `tools/build_release.sh` stop |
| `mid-insn`, `pad`, `data` | inside an instruction, padding, data | nothing |

A seed splits a function, and that can turn its inner jumps into new stubs. So run the check again until it finds none. For this game it
took four passes.

**Controllers.** Only the thread that pumps SDL's events may open, close or list pads. SDL's pad list has no lock: a rescan on the game's
thread while a pad was unplugged ended in "pointer being freed was not allocated". `xbox_input_rescan()` therefore runs on the main thread, and
the game's thread only reads open pads under a lock. `RECOMP_PAD_HOTPLUG_TEST=<ms>` forces rescans: about 3,600 of them in 120 s gave no
abort.

**Handles.** A handle closes once, and an object lives until its last reader has let go (`win32_compat.c`, test `win32_compat`).

## 3e. Unwind thunks are not seeded

`tools/immscan.py` lists numbers in the code that point at code. It finds 331 addresses in `0x1BDE20..0x1C4B7B` that are no function start.
All are the same thing: `mov eax, <unwind table>; jmp 0x1B2442`, a C++ exception handler, pushed by a function's prologue. They run only when
the game raises an exception, and no run ever did. **None is seeded.**

## 3f. Game facts

- **XDK.** This game's XDK (5558) has the same D3D, DirectSound and C runtime code as Underground 2's (5849), apart from addresses. The game code
  differs, so patches of Underground 2 do not carry over: find the function by its instructions.
- **Wrapped library functions** (`games/nfsu/hooks.c`): Swap `0x1CF6C0`, fence wait `0x1D0340` (device pointer `0x1DE9E8`), vblank handler
  `0x1D9BB0`, PGRAPH handler `0x1DA120`, DAC palette `0x1D950E`, DSP command post `0x1E4CA1`, AC'97 reset `0x1EA5B2`, DirectSound lock
  `0x1E28B0` and unlock `0x1E28D2`, `memmove` `0x1B3640`. Without the D3D wrappers the boot stalls at `0x1D9C2D` (`in al, dx`).
- **Seeds the game needs at run time:** `0x781F0` (without it loading a car crashes), `0x1EBC9C`, `0x1EC4DA`, `0x1F0717`, `0x1EFCB2` (USB).
- **Race teardown** (`0x11BC20`): once a model node held the allocator's `0xAA` fill as its link, and the unlink wrote through it. The hook
  clears such a node and logs `[node]`.
- **Movies** are EA `.mad` files, played by the game's own decoder. The Xbox's video overlay is never used.
- **Lifter rules this game needs:** the target of a conditional jump is not the start of a new function, and numbers written as D3D push
  buffer words are not function addresses. Without the first, the EA Trax list left a register wrong.
- **DAC palette.** The game loads the scan-out gamma ramp six times from boot to race, always the identity ramp. So the Gamma row works on the
  picture as the game drew it.

## Missing road and floor near the camera: clip-range cull depth

**Seen.** The road beside the car and the garage floor were missing in sharp triangles.

**Cause.** The Xbox's graphics chip drops a pixel whose window depth is outside `[CLIP_MIN, CLIP_MAX]`. Window depth is linear on the screen.
Metal interpolates an ordinary shader value with perspective, so each corner counts by `1/w`. On a large triangle with corners in front of the
near plane, those corners pulled the depth of the whole triangle out of the range.

**Fix** (`mtl_translate.c`). The vertex shader writes `(window depth * w, w)`, both linear in clip space. The pixel shader tests their
quotient when `w > 0`. `RECOMP_MTL_ZCULL=0` turns the cull off.

**Evidence.** At the start line, a 220x80 pixel area at the bottom left had 58 % bluish pixels before and 0 % after. Switching one suspect off
at a time found the cause: `RECOMP_CULL=0` and `RECOMP_MTL_ZCLAMP_PIXEL=0` left the hole, `RECOMP_MTL_ZCULL=0` drew the road. The test
`mtl_translate` draws a near and far strip with this case. The race stayed identical over 2,670 steps.

**Not explained.** One picture taken at 4x showed a yellow rectangle on a loading screen. It was not seen again.

## Detail distance

**Seen.** Far road, barriers, buildings and traffic cars changed their model between two frames.

**Cause.** The game's own level of detail. It picks a model by the object's size on a 640x480 screen, which is easy to see at high resolution:

- scenery: `sub_0004C0E0` returns the size; its caller `sub_0004C1B0` takes the first of four models whose threshold the size reaches;
- cars: `sub_001298F0` uses the table {120, 45, 20, 0} at `0x2047F4`, and the value 18 at `0x204804` for a cheaper path.

**Fix.** The row Detail Distance (`NFSU1_DETAIL_DISTANCE`: Original, 2x, 4x, 6x, 8x). `games/nfsu/hooks.c` multiplies the scenery size and
divides the car table by the factor. The table is checked against the original values first. Only the drawing code reads either.

**Evidence.** Original against 4x: identical over 1,544 race steps, with finer far cars and lamps in the pictures. No cost was measured on the
M1 Pro. The changes still happen, only farther away. Older Macs were not measured.

## Settings that change while the game runs

- **Aspect Ratio.** `game_picture_set` changes the shape live. The view, the race display, the menus and the size of the render surface read it
  every frame. The shape travels with its frame, so a frame in flight is shown in the shape it was drawn in. A change in the menus gives the same
  race pictures as a start with that shape (difference 0).
- **Frame Rate.** The row sets a wish. `adopt_mode` in `games/nfsu/steplock.c` takes it only outside a race, so a race never changes its step
  half way. A change in the menus gives the same 2,055 race steps as a start with 60.
- **Resolution Scale.** The render surfaces are made again when the scale or the shape changes. The first 700 race steps are equal at 1x,
  4x, 6x and 8x.
- **HDR** is the exception: it needs a restart.

## Picture shape: drawn at 4:3, 16:9 or the screen's shape, never cut

**Cause of the problem.** Zooming a finished 16:9 picture to fill a 16:10 screen cuts the race display at both sides.

**Fix.** One shape for the whole picture, `xbox_video_aspect()`, between 4:3 and 16:9. With `wide` = shape x 3/4:

- race view: the projection's `m00` is multiplied by `1/wide`, so the height stays and the sides show more;
- 3D menus: `m11` is multiplied by `wide`, so the view loses some of its top and bottom;
- race display: objects left of 280 or right of 360 move outward by `320 x (wide - 1)` (`nfsu1_hud_shift`): 106.7 at 16:9, 64 at 16:10, 0 at
  4:3; menus over the race are un-squeezed by `wide`;
- Square Pixels widen the 640 columns by `wide`; the picture is centred, with bars where the window has another shape.

16:9 is the default: the wide view and the race display were made and checked for it. The Xbox's widescreen flag stays on at 4:3, because the
game draws the same frames with it on or off.

**Evidence.** Pictures in a race and in the pause menu at 16:9, at Screen on a 16:10 display and at 4:3: the race display is whole in all three.
A display wider than 16:9 gets 16:9 with bars. It was not tried.

## Game clock: Xbox step lock

**Cause.** The main loop `sub_0004DF80` measures the wall time of each frame and gives it to `sub_001410D0`. That makes one game step from it, 60
to 180 ticks of 1/3600 s. So the physics followed the Mac: a race differed from run to run and with every hitch. The Xbox flips every two vblanks
in a race, which gives 121 to 123 ticks, 29.97 times a second.

**Fix** (`games/nfsu/steplock.c`, pure rules `nfsu1_lock_*` in `games/nfsu/logic.c`):

- **Default, Frame Rate 30.** Every step gets the Xbox's frame time: `2 x 1001/60000` s in a race, `1001/60000` s in the menus. The game's own
  arithmetic makes the ticks. A late frame is followed by one-vblank flips until the game has caught up. More than 4 steps behind is given up:
  the game waits, it never jumps. Two rounding rests (`[0x2CA430]`, `[0x2CA42C]`) are zeroed before a race's first step, so each race starts
  in the same phase.
- **Frame Rate 60** (`NFSU1_FPS60=1`, off by default, "changes game"). Every step gets 0.01672076 s (float `0x3C88F9FC`) and is flipped every
  vblank. That is 61 ticks at every step. The physics differ from the Xbox's by about 1 to 3 %. Study: [step-lock-60.md](research/step-lock-60.md).
- **Step clock.** In a race, eleven reads of the time-stamp counter feed game state, such as the seeds of effects. They read a counter
  driven by the steps. All other reads keep the real one. Without this the random state drifted in 2 of 4 races, though no car changed. The list:
  [step-lock-30.md](research/step-lock-30.md), section 9.

**Evidence** (240 s, every racer compared):

| Compared | Frame Rate | Steps | Result |
|---|---|---|---|
| two runs | 30 | 5,365 | identical |
| two runs | 60 | 10,362 | identical |
| three runs with stalls of 150, 250 and 300 ms against one without | 30 | 5,297 to 5,361 | identical |

Flips over windows of 600: all two vblanks apart at 30 (p95 34.1 ms), all one apart at 60 (p95 17.6 ms). The race runs 29.99 steps a second.
On a 60.00 Hz display the simulation is 1.0167 times wall time; on an Xbox it is 1.0157.

**Switches.** `NFSU1_STEP_LOCK=0` gives the game its wall-clock step, `NFSU1_STEP_CLOCK=0` turns the step clock off. Both are for tests, like the other
tools in the header of `games/nfsu/steplock.c`.

**Open.** The readers of three stamps (+0x294, +0x238, +0x7C) were not found. Career, replays and split screen were not compared step by step.

## Present pacing: every frame for whole refreshes

**Cause.** A frame reaches Metal just after the emulated vblank. Shown "as soon as possible", it appeared 12 to 19 ms later, so on a 120 Hz
display a steady 30 fps came out as 3, 4 or 5 refreshes. A ProMotion display also does not show a frame at the time asked for, but at its own
next step.

**Fix** (`mtl_pace.c`, `mtl_render.m`, `nv2a_post.m`).

- Each frame is shown a fixed number of refreshes after its own vblank (`lead`, 2 at the start, at most 4).
- The time asked for lies on the display's own grid, counted from the last frame it showed.
- `lead` grows when three frames come late close together. It shrinks again only when every frame of a longer stretch was ready early enough.
- The vblank itself is kept on the display's grid. `RECOMP_PRESENT_LOG=<file>` writes one line per frame shown.

**Evidence.** Built-in 120 Hz display, time between shown frames in a race, in refreshes:

| | Without the fix | With it |
|---|---|---|
| 30 fps | 3: 654, 4: 4,244, 5: 396 | 4: 5,365 of 5,365 |
| 60 fps | 1: 485, 2: 10,176, 3: 242 | 2: 10,903 of 10,904 |

The race is identical with and without the pacing. The cost was about 9 ms more delay at 30 fps. The rule that shortens `lead` again is newer
than this table; the test `mtl_pace` covers it. Not measured: a 60 Hz display, an external display, a window moved between displays.

## Pause: the settings menu pauses a race

**What.** Opening the settings menu while driving makes the game show its own pause menu, so the race clock stops. Closing it sends nothing: the
game's pause menu stays, and the player goes on with Start (Options).

**How** (`games/nfsu/host.c`, decision `nfsu1_pause_read` in `games/nfsu/logic.c`). On the game's thread, at the first controller read after the
opening, the port decides once whether the player is driving: the flow `[0x283434]` is 6 and the race clock `[[0x273868]+0x14]` has moved since the
last step. Only then is Start pressed, for at most 3 reads. The clock must stop within 30 more reads, else the log says `[pause] not confirmed`.

- A stopped clock is not driving, so the press can never close a pause that the player opened.
- Before the green light the clock is 0, so no press is sent. See "The settings menu and the countdown" below.
- Back + Start also opens the settings menu. Neither button reaches the game while the pair may still be coming (`engine/src/common/xbox_pad.cpp`,
  test `nfsu_pad`).

**Evidence.** Three runs per case, all equal:

| Menu opened | Start sent | Race clock |
|---|---|---|
| in the front end | no | - |
| before the green light | no | the race starts behind the menu |
| driving straight, in a drift, in a crash | yes | stops 3 to 4 steps later (81 to 102 ms), held for the whole 10 s |
| in the game's own pause | no | stays stopped |
| last 2 s of a drag race with a blown engine | yes | runs on to the end; the game ignores Start there |
| on the result screen | no | stays |

A race without the menu is identical with and without this code, over 5,758 steps. The last 2 s before a normal finish were not tried.

## Renderer rules

Files: `engine/xboxrecomp/src/nv2a_metal/`. What the code relies on:

- **New shaders do not leave holes.** A draw whose shader is not ready waits for it, within 200 ms per frame for all draws together
  (`RECOMP_MTL_COMPILE_WAIT`). Later ones in that frame are skipped and counted in the `[hitch]` line. A 95 s race with an empty cache skipped 0
  draws; the longest wait was 152 ms.
- **Known shaders are built at start** from a record file in the player folder. One process may write it (`flock`). A damaged end is cut off, and
  another version is built again.
- **Staging.** Vertices, constants and textures of a frame go into a 32 MB buffer. When it is full, a spare one is used. When none is ready, the
  CPU waits for the GPU: a slow frame, not a wrong one. The log line starts with `[mtl] frame N: staging ring`.
- **Instancing.** Equal draws that differ only in constants become one call. In a race about 2,500 draws become about 1,350.
- **Shader language.** Shaders are compiled as Metal Shading Language 3.0 (`RECOMP_MTL_LANG` overrides it). With the system's newest version one pixel
  shader took about 540 ms, with 3.0 about 43 ms.
- **Switches for single rules:** `RECOMP_MTL_STENCIL_ZERO`, `RECOMP_ATEST_ROUND`, `RECOMP_MTL_ZCLAMP_PIXEL`, `RECOMP_VK_INSTANCE`,
  `RECOMP_INLINE_FF`. Each is `0` for off.
- **Not used by this game** (looked for in a race): polygon offset, bump and signed textures, projected texture stages, fixed-function draws with
  vertices written inline.

**Off-screen culling** (`nv2a_vsh.c`, `nv2a_vtx.c`). The executor runs the position part of a vertex program on the CPU to skip draws outside the
screen. `RECOMP_CULL_CHECK=1` compares it with every vertex: 0 mismatches in three whole races. `RECOMP_CULL=0` turns it off.

## Kernel rules

Files: `engine/xboxrecomp/src/kernel/`, `engine/xboxrecomp/src/platform/`.

- One guest thread runs game code at a time (`guest_sched.c`). A thread that `NtSetEvent` wakes gets the lock next, as on the console
  (`RECOMP_WAKE_HANDOFF=0` turns this off).
- A timer's old signal is cleared before the timer is set again. Otherwise a one-shot timer could be lost and the game clock stood still.
- The interrupt words of the graphics chip are changed only by atomic bit operations, since several threads set different bits.
- `KeTickCount` only moves forward (`ke_tick.h`), also when two threads publish it.
- The runtime's own threads get their memory from the thread that makes them, so the game's heap starts in the same order each time.
- **Quit** (`host_quit` in `engine/src/apple/mac_main.c`): save the settings, pause the sound, wait until the game's file writes were quiet for
  0.5 s, wait for the GPU, end. An open save file gets up to 15 s. Test `quit_wait`. A save written at the very moment of Exit Game was not tried in the
  game.

**Evidence.** 22 race starts and restarts and 20 minutes of front end and races in turn gave no hang. A dropped timer
(`RECOMP_TIMER_DROP_TEST=90`) was caught by the game's watchdog 3.5 s later.

## Backport from NFS Underground 2

### Lifter: flag joins

**Cause.** When the paths into a conditional jump set the flags with different instructions, the lifter tested a variable that nothing sets. The
branch was never taken.

**Fix.** Each path stores the flags it made, and the jump reads those. Tests: `test_flag_join.py`, `test_flag_join_backedge.py`,
`test_flag_join_runtime.py`. Three functions of this game are affected:

| Function | What it is (read from the code) |
|---|---|
| `sub_00045D90` | a one-time step at the race start, on a path for special modes |
| `sub_000837D0` | an event that mirrors two directions on a car body |
| `sub_001EF455` | the USB library: the end of one of two transfers |

None of them ran in the route from boot through the garage to a Quick Race. So these branches follow the x86 code but were never seen.

### No ambient occlusion

The renderer can darken corners (`RECOMP_AO=1`). In this game it draws hard, straight grey bands on flat road, for example under the overpass at race
step 2250 of the proof route. So the menu offers Bloom only, and that row always sets `RECOMP_AO=0`. The switch is for tests.

### The settings menu and the countdown

The game opens its pause menu in the intro and in the countdown too. Start at race step 200 moved the green light from step 391 to 701, Start at step
330 to 626. The port still sends no Start before the green light. The race clock is 0 then, and no sign was found that tells the game's own pause from
a running intro, so a press could close a pause that the player opened. The next step would be to find the pause flag in the game's pause menu code.

### The race display in other shapes

The race display moves with every draw, so a change of shape in the race's intro is right at once. At 16:9 the lap panel stands 3.3 % and the
minimap 2.7 % from the left edge. The extra shift that Underground 2 uses would push them off the screen.

## Backport from FlatOut

### Lifter and disassembler

These rules came from bringing up two other games. The number tells how many functions of this game contain the case.

| Rule | Functions here |
|---|---|
| `cpuid` answers as the Xbox's Pentium III | not counted |
| `fcmovcc` moves only when its condition holds, and does not end a function | 11, the minimum and maximum helpers |
| an x87 compare with NaN sets the flags for "unordered" | 5 |
| `lahf` after `fcomi` reads that compare | 1 (`0x72200`) |
| a jump at a join uses the result saved by the instruction that set the flags | 14 |
| `fprem`, `fxtract`, `fscale` as on the x87 | 4 |
| interrupt level and DPC state are kept per thread | 9 |
| padding, strings and tables are not function starts | 72 false starts avoided |

**Seeds.** `tools/immscan.py` also looks for `push function; push "name"`. It found three EA graphics handlers that the game registers by name:
`0x1717D0` (`EAGL::TAR`), `0x1735C0` (`EAGL::GeoPrimState`), `0x1765E0` (`Model`). They are seeded; none was seen running.

**Evidence.** The race with and without these rules is identical over 3,972 steps at 30 and 9,290 at 60. Five race pictures are equal byte for byte.

### Kernel

`PhyGetLinkState` reports no network cable, so the game sees no network. A refused start of the Xbox dashboard returns to the game with an error.
Neither path was reached in the tested routes.

### Sound (APU)

- A looping voice plays its last sample in every lap (test `apu_loop_end`).
- A short gap in the host's sound stops the chip's clock; it does not drop sound frames.
- The output is linear up to 80 % of full scale; louder peaks are bent softly.
- Volume changes are ramped per 32 samples, and the resampler is a Hermite curve.
- `RECOMP_APU_BIN_STATS=1` prints the level of each mixer bus every 5 s.

On the proof route (`RECOMP_AUDIO_DUMP`) the race is at -20.2 to -16.9 dBFS, its highest peak is 28,898 of 32,767. Nothing reaches full scale.

**LFE.** The Xbox's stereo output drops the bass channel (LFE). In this game's movies three voices play on that channel alone, so dropping it
loses their sounds. `games/nfsu/game.c` therefore sets `mcpx_apu_set_lfe_gain(0.70710678f)` before the boot: -3 dB to both sides. With every other bus muted,
the output is the LFE bus less 3.0 dB, and silent without the call. Menus and races use buses 0, 1, 2 (engine and speech), 4 and 5.

**Music at the race start.** A music buffer has three voices, and each must report that it has stopped. Otherwise the game waits for ever on its way into
a race. The mixer reports one stopped voice per frame, in turn.

## Backport from Harry Potter and the Sorcerer's Stone

- **Division.** `div` and `idiv` read the divisor before they write. A zero divisor or an overflow calls `recomp_div_fault`
  (`engine/src/common/diag.c`), which logs and goes on; `RECOMP_UNIMPL_TRAP` stops there. This game has 230 divisions; no fault was seen.
- **Shifts.** A shift or rotate by `CL` whose count is 0 changes no flag. No jump in this game depends on it.
- **Registers.** All guest registers are one thread-local block, `g_recomp_cpu` (`recomp_cpu.h`), so a function needs one thread-local access, not one per
  register.
- **Interrupts.** Work queued by an interrupt handler runs when that handler returns, and the USB controller starts a pass as soon as the driver
  fills a list.
- **Finding a stutter.** `RECOMP_HITCH_PROF=<file>` samples every thread while a flip is late, and `tools/hitch_report.py` reads the file.

**Evidence.** The race with and without these changes is identical over 4,035 steps at 30 and 5,048 at 60.

## Overlay and installer from the HP1 port

- **Mouse pointer.** SDL hides the pointer in a way that macOS applies only after a mouse event, so a still pointer stayed over the game. The host now
  hides it itself, again after a focus or size change, and only over the game's picture (`apple_window.m`, test `sdl2_key_test`). In full screen with a
  still mouse the pointer shows only while the menu is open. A window and Cmd+Tab were not captured.
- **Resolution Scale.** Each choice names its size. The first start takes the smallest step that fills the display, at most 7x, or 2x when the display
  is unknown. Proof and speed: [settings audit, section 9](settings-audit-nfsu.md#9-resolution-scale-sizes-the-first-step-and-its-cap).
- **Saved settings.** `settings.ini` holds only what the player changed. Two starts without a change leave only its title line.
- **Installer.** Rebuild and Remove refuse to work while the game runs. The step Finish cannot be stopped. Checked from the DMG in a throwaway `HOME`:
  install, update from 0.2.5, reinstall, Remove with and without the saves, Stop during the copy, and a wrong disc. An install took 285 s on the M1 Pro.

**Update from an older version.** `games/nfsu/installer/migrate.sh` copies saves from `UDATA` and `TDATA` in the old game folder to `saves/xboxrecomp`. It also
renames old keys in `settings.ini` and keeps the old file as `settings-before-0.2.5.ini`. An old frame rate choice is dropped, because it would
switch on the row that changes the physics. Tests: `games/nfsu/tests/test_nfsu_upgrade.py`.

## HP1 engine review and shared UX fixes

**Does the sound's timing change a race?** The audio chip runs on the Mac's clock. In the Chamber of Secrets port a slow Mac made a sound end some
steps earlier, and that changed the game. So the proof race was run with every core kept busy:

| Frame Rate | Load | Late steps | Against the quiet run |
|---|---|---|---|
| 30 | 10 busy processes for 120 s | 193 over 50 ms (quiet: 95) | identical, 4,115 steps |
| 30 | 20 busy processes and one stall of 3 s | 332 over 50 ms | identical, 4,050 steps |
| 60 | 20 busy processes | 608 over 33 ms (quiet: 62) | identical, 6,730 steps |

The race does not depend on the sound. Pressure on memory, GPU or disk was not tried.

## A movie could stand still for ever

**Seen.** Once in 60 starts, in the logo movie `na_boot.mad`. The memory of the stopped run showed a voice that was on, at its first sample, but
not in the chip's voice list. The movie waits for that voice.

**Cause.** The mixer walks the voice list on its own thread and notes a voice that is off. It reports it to the game at the end of the frame. If
the game switches the voice on in between, the report is wrong. DirectSound trusts it and takes the voice out of the list (`0x1E6921`, from its handler
`0x1E5423`).

**Fix** (porting kit `b64384c`). The mixer looks at the voice again, and that look and the report are one step for the game's own commands. Test
`apu_idle_report`.

**Evidence.** With the two moments held open for 3 and 5 ms, 9 of 12 starts stopped without the fix and 0 of 12 with it.

A second fault of the same kind, in a stream's packet lists (kit `e076bd1`, test `apu_stream_wait`), was found in FlatOut. This game does not use those
lists.

## Open: one picture test fails, without effect in the game

`post_effects` (`tests/post/run.sh`) fails only in its rows with `RECOMP_AO=1`, by up to 26 of 255 in 0.9 to 6.4 % of the pixels. No menu row sets that,
so no player sees it. The other 58 tests of `ctest` pass.

## Not verified

- Career to its end; replays and split screen; a scripted race to its finish line.
- The sound changes by ear, and HDR on an HDR screen.
- Macs other than the M1 Pro, 60 Hz and external displays, displays wider than 16:9.
- The functions named above as never seen running.
