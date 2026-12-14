# Step lock at 1/30 s (NFSU1_STEP_LOCK=30): research and prototype

Branch `wip/step-lock-30`, 2026-12-14. Off by default. Marks: **[code]** read in the lifted code or our source;
**[log]** seen in a run log here; **[sim]** the title's arithmetic replayed in Python with float32 rounding at its
stores; **[inferred]** concluded, not proven. Guest addresses are the stable reference.

**Goal** (the owner, 2026-12-14): the Xbox's game speed and physics as exactly as possible (step size, speed
against the wall clock, timers), identical whatever the display does, default unchanged with the lock off; frame
rate last. **Outcome:** with the lock every race gets the Xbox's step sequence; the simulation runs at 1.0167 x
wall time when the host keeps up (the Xbox: 1.0157, 2); the race timer is the sum of the steps. With a fixed random
seed (`NFSU1_SEED`) and the pad script read on the game's own thread, **all 8 racers are bit-identical across
display caps 30 and 60 and through injected host stalls, over the whole 178 s logged** (5355 steps from the green
light, 4 full-race runs). The random state itself also stays identical once the step thread's clock reads follow
the steps (`NFSU1_STEP_CLOCK=1`, 4.6). Off by default, nothing changes then (7).

## 1. The clock today [code]

Main loop `sub_0004DF80`, one iteration per presented frame:

1. `dt = elapsed(prev, now) * 0.001` (`0x1F48B8`), the whole previous iteration including its Present wait;
   `sub_001410D0(dt)` is called at `0x4E03E`, and the loop's timestamp is taken again right after (`0x4E047`).
2. `sub_001410D0(dt)` (unless `[0x2CA14C]` != 0, playback of a recorded step stream):
   `t = dt * 1.0167` (`0x207AB4`, float 1.016700029) `+ carry [0x2CA430]`;
   clamp to `[unit, 3.0 * unit]` with unit = `1/60` (`.rdata 0x1F8190`) on NTSC (`1/50`, `0x1F84A8`, on PAL),
   cap multiplier `[0x25314C]` = 3.0;
   `ticks = (int)(t * 3600 + 0.5)` (`sub_001408F0`) -> `[0x2CA428]`;
   `step = ticks / 3600` (`sub_001408E0`, `0x1FB030`) -> `[0x253164]` (seconds, float, the value the simulation reads);
   `carry = t - (int)(step * 4000 + 0.5) / 4000`. The carry is measured against the 1/4000 s game clock, not
   against the ticks, so **even a constant dt gives a varying tick pattern** [sim].
3. Later in the same iteration, after the world update and the render, `sub_00141200`: `[0x2CA448] +=
   (int)(step * 4000 + 0.5)` (game clock, 1/4000 s), a 60 Hz counter `[0x253144] += max(1, n)`, `[0x2CA434]++`.

So NFSU1 runs exactly one variable step per presented frame; the step size is the measured frame time x 1.0167.

## 2. The Xbox reference

- In a race the title asks D3D for a flip interval of 2 vblanks; in the front end 1 [code: the Present NOP method's
  interval field, `nfsu1_hooks.c` `uncap_flip_interval`]. On an NTSC Xbox that never misses a vblank, a race
  iteration is therefore 2 x 1001/60000 s = **1001/30000 s = 33.367 ms** [inferred: the console keeps up; not
  measurable here].
- rdtsc jitter changes the measured dt by microseconds; the title's carry absorbs it, so it changes a tick only where
  `t * 3600` is near a .5 boundary [inferred].
- Replaying the title's arithmetic [sim] with that constant frame time gives the tick pattern
  `122 122 122 121 123 122 121 123 122 121 123 122 ...`, mean **122.000 ticks (33.889 ms) per step**. At 29.97
  steps a second the simulation advances **1.0157 x real time**, and the 1/4000 s game clock `[0x2CA448]`
  **1.0167 x** (1.0167 is the title's own factor; the clock's rounding carry ties it to dt x 1.0167, the ticks
  are rounded separately) [sim; the 60 Hz study's emulation over 36,000 steps agrees]. So the Xbox's simulation
  itself ran about 1.6 % ahead of the wall clock [inferred from the code; the race timer on screen is in 5].
- Candidates for "the step that best matches the original":

  | Frame time handed to the title | Steps (ticks) | vs. Xbox |
  |---|---|---|
  | **1001/30000 s (2 NTSC vblanks), the lock's choice** | 122 122 122 121 123 ... (the Xbox's own pattern) | identical sequence [sim] |
  | 1/30 s (2 vblanks of a 60.00 Hz Mac display) | 122 122 121 123 121 123 ... | same mean, different order |
  | fixed 120 ticks (exactly 1/30 s, bypassing the title's arithmetic) | 120 every step | every step 1.67 % shorter |

  The lock hands the title the Xbox's frame time and lets its own code produce the ticks, so the step sequence is
  the one an Xbox that never drops a frame computes. Proven for the arithmetic [sim + log, 4]; that a real Xbox
  produced exactly this sequence is [inferred] (jitter at rounding boundaries could flip single 121/123 pairs).
- Wall-clock speed: the Mac's display runs at 60.00 Hz (the runtime's default display-synced vblank), not 59.94, so
  the lock makes 30.00 steps per second instead of 29.97: the simulation runs at 1.0167 x wall time instead of the
  Xbox's 1.0157, **0.1 % faster than an Xbox**.
  With `NFSU2_PRESENT=free` the runtime's vblank is 59.94 Hz and the speed matches exactly (at the cost of a repeated
  display frame every 16.7 s).

## 3. The prototype (`NFSU1_STEP_LOCK=30`, off by default)

Files: `engine/src/nfsu1_steplock.c` (new, MIT), the pure pacing rules in `nfsu1_logic.c` (unit-tested in
`tests/nfsu1_logic_test.c`), and three small hooks in `nfsu1_hooks.c`.

- **Step**: `sub_001410D0` is wrapped (lifted body kept as `sub_001410D0_gen`). With the lock, the frame time
  argument at `[esp+4]` is replaced by the title's last flip interval in NTSC vblanks (`2 x 1001/60000` s in a race,
  `1001/60000` in the front end, where the Xbox also ran at 60), and the title's own code computes ticks, carry and
  clocks. Playback mode (`[0x2CA14C]`) is left alone. Without the variable the argument is untouched.
- **Pacing**: one step per loop iteration cannot be split from the render in this game (the step, the world update,
  the render and the Present all run in one iteration of `sub_0004DF80`), so game speed = loop rate x step. The
  lock therefore owns the flip interval: the Present hook (`uncap_flip_interval`) asks `nfsu1_lock_flip` for each
  flip. A vblank counter in the D3D vblank hook counts real display time; the steps done say when each picture is
  due. A picture that is due or late flips at the next vblank (interval 1), otherwise at the title's interval (2 in
  a race).
- **Host falls behind** (decision): *catch up with whole steps*, never stretch a step. A late frame is followed by
  1-vblank flips until the steps owed are shown (each still exactly one locked step), so game time keeps the wall
  clock and the simulation stays bit-identical. More than 4 steps behind (a load, a long stall, a debugger) is given
  up and logged (`[steplock] N vblank(s) behind ... given up`): the game pauses there instead of running at 60 for
  seconds afterwards. Slow motion was the alternative (simpler, also deterministic) but drifts from the wall clock on
  every late frame; bigger steps (the Xbox's own behaviour, and NFSU2's lock) break bit-identity.
- **Display caps**: with the lock, `NFSU2_FPS_CAP` no longer changes a race: a 30 Hz simulation needs a 30 Hz loop
  here, so at "60" each step is shown for two vblanks, exactly as at 30 (the picture changes every 33.4 ms, like the
  Xbox; the front end stays at 60 as on the Xbox). Higher frame rates: out of scope (6).
- `RECOMP_VBLANK_HZ=120` is accounted for (vblanks per step doubled, interval field 3 = 4 vblanks) but **not tested**.
- Proof tools (all opt-in, diagnostic): `NFSU1_STEP_LOG=<file>` (one line per step: race step, frame time used,
  ticks, step, game clock, 60 Hz counter, the player car's words; host-dependent parts after `|`),
  every racer's position and velocity words and the random state `rng=`; host-dependent parts after `|`),
  `NFSU1_PAD_STEPS="step:buttons:steps,..."` (by green step; written into what `XInputGetState` (`sub_001ED1F7`)
  returns, on the game's thread: buttons, analog buttons and sticks replaced in a race), `NFSU1_SEED=<hex>`,
  `NFSU1_STEP_CLOCK=1` (4.6), `NFSU1_PROBE=1` (who draws random numbers or reads the clock in a race, from which
  thread; per-step draw list `dr=`), `NFSU1_STALL=<green step>:<ms>` (a deterministic host hitch),
  `NFSU1_MEMDUMP=<dir>:<steps>` (guest RAM and the physical mirror at race steps).
- **Player car** [log]: `[0x2C854C]` points to the player car's rigid body (written by `sub_0012BF00` from the race
  manager `[0x265AF4]`). Body `+0x60` position, `+0x70` velocity (m/s), `+0x80` angular velocity, `+0x90` orientation
  rows. Found by diffing RAM at race steps 600-602 with the throttle held: the body's velocity x step equals its
  motion to 0.6 %, and the race camera's eye (`0x261800`) sits on it. The racers' bodies are linked through `+0`
  (the 60 Hz study); the log walks that list (8 cars in a Quick Race with 4 racers: the rest is traffic or ghosts
  [inferred]).

## 4. Determinism (logs)

Setup: the existing wall-timed menu route to a Quick Race (Olympic Square, 4 racers, 2 laps), then
`NFSU1_PAD_STEPS="0:rt:1400,150:rt+left:40,300:rt+right:30,420:rt+b:20,600:lt:25,700:rt+x:5,900:rt+left:60,1100:rt+right:15"`,
throwaway HOME, 110 s, one instance at a time, on a shared, loaded machine. Compared with `cmp.py`: race step, frame
time used, ticks, step, clocks relative to the race start, and the player car's 12 words (position, velocity,
angular velocity, first orientation row) as hex.

**Today (lock off), cap 30** [log]: `in` (measured frame time) varies 3-205 ms (`off30`), ticks 60-180 (180 = the 3/60
cap on hitches, 123 times in one race), and two runs differ from race step 0. At cap 30 the steps are about
122 ticks, at 60 about 61, as the research expected.

**With the lock** [log]:

1. Every race has the same step sequence: frame time `3d08ab7c` (1001/30000 s) on every step, ticks
   `122 122 122 121 123 122 121 123 ...` from race step 0, in all 10 runs since the carry reset (at caps 30 and
   60, with and without load: one identical sequence over the first 1700 race steps). Without the reset the phase depended on how many menu steps ran (found in the first
   pair: different from race step 1).
2. The race does **not** yet start from the same state every run. The player car appears at race step 60 at one
   of several exact positions (6 different ones in 10 runs, e.g. `1651.925, 294.582` twice, `1652.815, 282.318`
   twice); the countdown ends 25-45 steps apart accordingly. Flow 5 is always exactly 71 steps and the clocks at the
   race start do not predict the variant (two runs with identical clocks started differently). **Cause** [code,
   found by the 60 Hz study, confirmed here]: `sub_0004DBA0` seeds the random state `[0x2503E8]` from the wall
   clock (`sub_00123280` + 0x12345678 via `sub_00123A70`); the variants are the random grid slot. `NFSU1_SEED=<hex>`
   re-seeds it after the original call. Wall-timed menu presses leaking into the race were another cause and are
   excluded (in a race `NFSU1_PAD_STEPS` replaces the pad).
3. Runs that start in the same variant are **bit-identical in every logged word of the player car**:
   - `N30a` (cap 30) vs `N60c` (cap 60): identical for race steps 0-566 (the countdown, then ~210 steps of
     scripted driving with steering, nitro, braking and a gear change); first difference at step 567;
   - `M30a` vs `C30b` (cap 30; the second with the step clock): identical for steps 0-526.
   Both pairs diverge at the same place on the track (x 1654, y 378-382, 22-23 m/s, the car spinning), with a
   jump in velocity: most likely the first contact with an opponent, whose own state is not logged and may come
   from the non-deterministic start [inferred]. One other same-variant pair (`N60b`/`C30a`) differed by one unit
   in the last place already at step 60.
4. At cap 60 with the lock each race step lasts 2 vblanks (1870 of 1879 steps in `N60c`; the rest are catch-up
   flips), exactly like cap 30 (1840 of 1849 in `N30a`): the picture changes every 33.4 ms, as on the Xbox.
5. **Fixed seed** (`NFSU1_SEED=1234ABCD`, same pad script, 140 s; runs `S30a`, `S30b` at cap 30, `S60a` at cap 60;
   compared with `cmpg.py` from the green light, `[[0x273868]+0x14]` turning non-zero, the 60 Hz study's anchor):
   - all three: the same grid slot (`1643.235, 276.114` at r60) and the green light at the same race step (r391);
   - `S30a` vs `S30b`: **identical in every compared word over all 2355 green steps**, contacts included, although
     their absolute game clocks differ (242013 vs 242554 at the green light: time spent in the menus);
   - `S30a` vs `S60a`: identical for green steps 0-902, then different at 903. Traced (next item): not the display
     cap and not a contact; the car was standing at a wall and the script presses throttle + left from step 900.
6. **The divergence traced** (2026-12-14):
   - With the lock, `NFSU2_FPS_CAP` changes nothing in the guest [code]: `uncap_flip_interval` sets the lock's
     interval before it looks at the cap, and the Vulkan pacing that reads the cap is off. "Cap 30 vs 60" was
     run-to-run variation.
   - Wall time does not leak into the physics: a 300 ms host sleep after green step 850 left the run identical
     over 1154 steps [log].
   - **Cause: the pad script's timing.** It was applied in `usb_gamepad_report_hook`, where the emulated controller
     builds its report on its own clock, so a press reached the game one step early or late at a step boundary
     (the 60 Hz study's finding; there the pad is replaced in `XInputGetState` and its runs stayed identical). Fix:
     the script now writes into what `XInputGetState` (`sub_001ED1F7`, called once per loop on the game's thread)
     returns: buttons, analog buttons and sticks, with a new packet number on every read. A proof-tool change; the
     game's own pad path is untouched.
   - After the fix, short runs (140 s; caps 30 and 60, stalls of 150 ms at step 400 and 300 ms at 850): 4 of 4
     identical over 2345-2357 green steps [log]. Full races with every racer logged (240 s, a longer script with
     contacts; cap 30, and cap 60 with a 250 ms stall at step 1500): **4 runs, all 8 racers identical over 5352-5362
     green steps** (`F30`, `F60`, `G30`, `G60`).
   - **The random state drifts without touching a car.** In two of those runs `[0x2503E8]` differs from step 3496
     (`F60`) or 171 (`G60`) while every racer stays identical to the end. The probe shows one extra draw in that
     step, from `sub_00077310`: a callback of the effect emitter `sub_000767A0` (reached through `sub_00076CD0`; what
     it draws is not identified [inferred: particles]) that seeds each new element with `rand(0xFFFF)` plus a
     time-stamp-counter read (`sub_00123280` at `0x7733C`). The wall clock in that seed changes how long elements
     live, so how many are spawned, so how many numbers are drawn from the shared state. All race draws are on the
     step thread (`sub_00077310` and `0x11108B`) [log]; the Xbox would drift the same way (its clock is real too).
   - **With `NFSU1_STEP_CLOCK=1`** (the step thread's counter reads follow the steps: one locked step of 733.33 MHz
     counts per step plus the read's index in the step; other threads keep the real counter) cap 30 vs cap 60 +
     a 250 ms stall: **identical in every racer and in the random state over all 5357 green steps** (`K30`,
     `K60`), and the cars equal those of the runs without it (`K30` vs `F30`). One pair; the drift had appeared in 2
     of 2 pairs without it.

So: with the lock, a fixed seed and the pad read on the game's thread, every racer is bit-identical across display
caps and host stalls over the logged race; with the step clock the random state is too.

## 5. Game speed against the wall clock

The race timer is the sum of the steps [log + screenshot]: in `L30a` the HUD shows 0:21.20 at frame 2700 and 0:31.38
at frame 3000, 10.18 s for 300 steps of mean 122 ticks (10.17 s).

| Run (race steps 60 to end, ~60 s) | game s / wall s | steps / s | short flips | vblanks given up |
|---|---|---|---|---|
| Lock, cap 30 `N30a` / `N30b` | 1.0168 / 1.0163 | 30.005 / 29.988 | 2 / 2 | 0 / 0 |
| Lock, cap 60 `N60a` / `N60b` / `N60c` | 1.0159 / 1.0171 / 1.0154 | 29.98 / 30.01 / 29.96 | 2 each | 0 |
| Lock, cap 30, machine busy `N30c` / `M30a` | 0.9990 / 0.9393 | 29.48 / 27.72 | 28 / 212 | 46 / 273 |
| Lock off, cap 30 `O30a` / `O30b` (frame dumps on) | 0.9855 / 0.9841 | 29.16 / 29.11 | - | - |
| Xbox at a steady 30 fps [sim] | 1.0157 | 29.97 | | |

- With the lock and a host that keeps up, the simulation runs at **1.0167 x wall time** (measured 1.0154-1.0171),
  0.1 % faster than an NTSC Xbox's 1.0157 because the Mac display is 60.00 Hz, not 59.94 (2).
- Without the lock, every frame over 50 ms is clipped to 50 ms and short iterations are raised to 16.7 ms, so game
  time drifts with the host's load; here it ran 1.5 % below wall time, 3 % below the Xbox.
- Under heavy load the lock catches up short delays (the "short flips") but gives up stalls of more than 4 steps
  (`M30a`: 273 vblanks over 60 s): the game then pauses instead of jumping. The per-step physics is unchanged in
  either case. (These rows are from a loaded, shared machine: no frame-time claims.)

## 6. What a higher frame rate would break (out of scope)

The owner's order (2026-12-14): reproduce the Xbox's game speed and physics first; frame rate last, and only if it
breaks neither. No in-between (interpolated) pictures. With the lock the display may do anything: the steps, the
car and the race timer stay as logged in 4 and 5. What breaks if the loop itself ran faster:

- **One step per loop iteration** [code]. Step, world update, render and Present are one iteration of
  `sub_0004DF80`. With a fixed step, a loop at 60 runs the game at 2x; at 120, 4x. The lock prevents this by
  owning the flip interval (a race keeps 2 vblanks per step at any cap).
- **Without the lock** a faster loop changes the step itself: about 61 ticks at 60 (today's default, already not the
  Xbox's physics), and at 120 the floor of 1/60 s (`0x1F8190`) lifts every 8.3 ms frame to 16.7 ms: 2x game speed.
- **The 60 Hz counter** (`sub_00141200`) adds at least 1 per step, so it would run ahead at any loop rate above
  60.
- **Step-counted work**: the race's step count `[0x25315C]` (reset at race start) drives round-robin jobs:
  `(n+1)&7` in `sub_00065EC0` (physics range), `%32`, `%8`, `%60` in `sub_00037CF0`, `%10` in `sub_0003DE90`
  [code, found by the 60 Hz study]. More steps per second run that work more often in real time than on the Xbox.
- **Front-end animations** step once per frame (the front end runs 1 vblank per frame as on the Xbox; doubling it
  doubles their speed) [inferred from the research note; not tested].
- Real higher frame rates without these effects need either a smaller simulation step (a different physics, not
  the Xbox's) or extra pictures between steps (ruled out by the owner).

## 7. Cost and the default

With no variable set the hooks pass everything through: the step's argument is not written, the counter read
returns the real value, the Present path is the old one (`tools/smoke.sh` on the branch: OK, no `[steplock]` line,
`[fps] flip interval 2 -> 1 vblank (uncapped)` as before). Unit tests: `ctest` 10/10.


Per step: one float written on the guest stack, a few integer operations; per vblank: one atomic increment; per
Present: one comparison; per `XInputGetState`, random draw and counter read: a check of a flag. The step log, pad
script, probes, stall and RAM dump are off unless their variable is set (smoke rerun after these hooks: OK, no
`[steplock]` or `[probe]` line). No frame-time
claims were made (shared machine).

## 8. Decisions for the owner

1. **Which step to lock to.** (a) *Recommended for "closest to the Xbox":* the Xbox's frame time (2 NTSC vblanks)
   through the title's own arithmetic, as prototyped: the exact Xbox step sequence (121/122/123 ticks), game time
   the Xbox rate (sim 1.0167 x wall here, 1.0157 on a 59.94 Hz Xbox). (b) A fixed 120 ticks (exactly 1/30 s): game time = wall time, every step 1.67 %
   shorter than the Xbox's. (c) The 60 Hz lock (sibling session): real 60 fps, the step sequence of today's
   default, not the Xbox's.
2. **Late frames.** Prototype: catch up with 1-vblank flips, give up beyond 4 steps behind (pause). Alternative:
   pure slow motion (simpler; drifts from the wall clock on each late frame). Both keep the physics identical.
3. **Display.** With the lock the game runs at the Xbox's 30 fps in a race at any display setting (each step shown
   for 2 vblanks; the front end at 60 as on the Xbox). Higher frame rates are out of scope (6).
4. **The step clock.** Make the step thread's counter reads follow the steps part of the lock (now the separate
   `NFSU1_STEP_CLOCK=1`)? Pro: the random state stays identical whatever the host does (4.6). Con: the effect seeds
   no longer change with wall time (on an Xbox they did); untested over many runs and in the front end (it is
   race-only). *Recommended:* yes, inside the lock, after more runs.
5. **Default.** Keep `NFSU1_STEP_LOCK` off (as now) until 4 is decided and the lock is tried on a quiet machine;
   then decide whether it becomes the Original row of a "Simulation" setting.

## Files and how to reproduce

`engine/src/nfsu1_steplock.c`, `engine/src/nfsu1_logic.c` (`nfsu1_lock_*`), `engine/src/nfsu1_hooks.c`
(`sub_001410D0`, `sub_00123280`, `sub_0004DBA0`, `sub_001ED1F7`, `sub_001235A0`, vblank and Present hooks),
`engine/tests/nfsu1_logic_test.c` (`test_step_lock`).
A run: `NFSU1_STEP_LOCK=30 NFSU1_STEP_LOG=steps.log NFSU1_PAD_STEPS="0:rt:1400,..."` plus the usual menu route
(`RECOMP_PAD_SCRIPT`); compare two logs on the part before `|`, aligned on the green step (`g`). The comparison and speed scripts and the logs of this
study are kept outside the repository (scratch), not committed.

## 9. The step clock: every reader of the counter (2026-12-15)

`sub_00123280` returns the low 32 bits of the time-stamp counter (the runtime scales it to 733.33 MHz). It has 61 call
sites [code]; the race probe (`NFSU1_PROBE=1`) showed which run in a race and on which thread [log]. The step clock
changes only the reads that feed game state, in a race (flow 6), on the step thread: they get `base + vblanks of steps
x 12,233,333 + n` (n = the index of such a read within the step; base = the real counter at the race's first such
read). Every other read keeps the real counter. Analysed from the lifted code (helper `sub_001232A0(a,b)` = `max(0,
b-a-4) x [0x2C66B0]` ms, signed, so gaps over 2.93 s give 0, as on the Xbox).

| Reader (return address) | Function | What the value does | In a race | Step clock |
|---|---|---|---|---|
| `0x7733C` | `sub_00077310` | effect-element seed `rand(0xFFFF) + counter` | step thread | **follows the steps** (the random-state drift of 4.6) |
| `0xFBD40`, `0xFBD61` | `sub_000FBD10` (object `[0x2BEF9C]`, racers at +0x168) | ms since the last frame -> `[obj+0x178]`, stamp `[obj+0x17C]` | step | follows (a frame delta; ~33.4 ms) |
| `0x1127F` | `sub_00110FC0` | slot stamp (+0x238) | step | follows |
| `0x111C07`, `0x111FF3`, `0x11200B` | `sub_00111990`, `sub_00111FE0` | timer stamp; ms since it into timers +0xD4/+0xD8 that drive a timed blend [inferred: visual/sound] | step | follows |
| `0x1142B6` | `sub_001142A0` | stamp +0x7C | step | follows |
| `0x1157EB`, `0x115803` | `sub_001157E0` | ms since the last frame -> +0x278, stamp +0x27C | step | follows |
| `0x116A21` | `sub_001168D0` | start stamp of a timed item (+0x294; duration +0x234) | step | follows |
| `0x4DFA7`, `0x4E1BD` | `sub_0004DF80` main loop | frame start/end stamps for its FPS statistics (`sub_0004DD80`, written, never read) | step | real |
| `0x4DF91`, `0x4E02C`, `0x4E04C` | `sub_0004DF80` | the loop's measured frame time | step | real: the lock replaces it; a step-driven value would read ~0 across the step boundary |
| `0x13B4A`, `0x14208` | `sub_00013B30` | times itself into `[this+0x5C]` (no reader) | step | real (profiling) |
| `0x79DFF`, `0x79E1B`, `0x11BE56`, `0x11BE89`, `0x11C03C`, `0x11C08F`, `0x11CA27`, `0x11CA66`, `0x11CAF0`, `0x14906A`, `0x149075` | `sub_00079C70`, `sub_0011BE50`, `sub_0011C030`, `sub_0011CA20`, `sub_00148FD0` | profiling: deltas dropped or summed into write-only statistics | step | real |
| `0x2FDB7`, `0x4BC2A`, `0x4E545`, `0x79C7C`, `0x7CFA6`, `0x7D709`, `0x111E3D` | various | value overwritten unused | step | real |
| `0x2B6B4` ... `0x2B84E` (7), `0x2A7B8` | `sub_0002B500`, `sub_0002A770` (stream read scheduling) [inferred] | deltas thrown away; stamps only feed them | step and another thread | real: these reads come when I/O finishes, so counting them would shift the others |
| `0x2F1A6`, `0x2F1AD` | `sub_0002F0E0` (replay pacing) | spin-wait `while (elapsed < x)` | not seen | real: on a counter that moves one count per read it would spin ~733,000 reads per ms |
| `0x4DBCD` | `sub_0004DBA0` | the race seed (`NFSU1_SEED` replaces it in proofs) | before flow 6 | real (seeded before the race; the original behaviour) |
| `0xFC06A`, `0xFC0E8`, `0xFC122`, `0xFCCD2`, `0x111612`, `0x1116E4`, `0x117B07`, `0x117B29`, `0x11BD77`, `0x11BDC2`, `0x11C3F2`, `0x13B841`, `0x1413ED` | sound fades [inferred], init stamps, a timed cue, profiling, dead reads, a path whose stamp is never written | not seen in a race | real |

Why the rest of the game is unaffected: menus, movies and loading (flows 3/4/5) never use the step clock; sound runs
on its own threads with the real counter; the race timer is the game clock `[0x2CA448]`, made from the steps, not
from this counter (identical with and without the step clock, 4.6). Open [unverified]: the readers of the stamps at
+0x294, +0x238 and +0x7C were not found; none of the other six counter functions (`rdtsc` in `sub_0015D370`,
`sub_0016CB50`, `sub_00177690`, `sub_00178120`, `sub_001781C0`, `sub_001D99A0`) touches those offsets, so a
real-minus-virtual difference on another thread is not expected. At a race's end the real counter is ahead by the
race's lag (30.00 vs 29.97 steps a second, plus stalls given up); a delta across that jumps once, inside the
title's own 3-step clamp. Analysis: read-only review of the lifted code (a sub-agent, then checked here), 2026-12-15.

## 10. Final design (integrated 2026-12-15, branch `wip/steplock`)

The owner's decisions (2026-12-14): the 30 Hz lock with the Xbox's step sequence is the default (the original game);
60 fps is a Tweak marked as changing the game, using the 61-tick lock of the 60 Hz study; the step clock is on in both
modes; never interpolate frames.

- One module, `engine/src/nfsu1_steplock.c`: mode 30 (default) or 61 (`NFSU2_FPS60=1`); `NFSU1_STEP_LOCK=0|30|61`
  overrides for tests. Both use the same pacing (`nfsu1_lock_step` / `nfsu1_lock_flip`): 30 with the title's
  interval (2 vblanks in a race, 1 in menus), 61 with 1 vblank always and the constant `dt` `0x3C88F9FC`.
- The step clock (section 9) follows the steps only at the 11 reads that feed race state, allow-listed by return
  address; `NFSU1_STEP_CLOCK=0` turns it off.
- The proof tools of this study (seed, step log with every racer, pad script on `XInputGetState`, probes, stall,
  flip stats, RAM dump) stay, each behind its own variable, off by default. The 60 Hz study's own copies (car log,
  step script, trace) are not taken: one set of tools.
- Settings: no Frame Rate row; Tweaks "60 fps" (Off/On, restart). Old `fps` / `NFSU2_FPS_CAP` lines are dropped by
  the installer's settings migration.
- Results with this build: `docs/PORTING.md`, "Game clock: Xbox step lock" (default twice, 60 fps twice, three host
  stalls: identical in every racer and in the random state; flips 600/600 at 2 or 1 vblanks).

