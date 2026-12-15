# NFSU1 (Xbox): locking the game step to 1/60 s

Research and prototype, 2026-12-14, branch `wip/step-lock-60`. Code: `engine/src/nfsu1_hooks.c` (the step-lock section
at the end) and `engine/src/nfsu1_logic.c` (the pad-script parser, unit-tested). Everything is off unless an environment
variable is set; with none set the hooks only observe (they call the lifted bodies unchanged).

Marks: **[code]** read in the lifted C (`engine/gen`, guest addresses are the stable reference); **[run]** seen in a
logged run; **[emu]** computed by an emulation of the title's arithmetic (float32 stores, double x87 math), checked
against **[run]**; **[inferred]** concluded, not proven. No frame-time claims: the machine was shared.

## Summary for the owner

- **The game step is a function of wall time today.** One step per presented frame, `dt` = the frame's wall time
  x 1.0167, clamped to [1/60, 3/60] s, in 1/3600 s ticks. [code] So 30 fps and 60 fps integrate the physics with
  different steps, and host jitter goes straight into the step (unlocked 60 fps: 60, 61, 62, 63... ticks). [run]
- **The lock works and is deterministic.** `NFSU1_STEP_LOCK=60` gives 60 ticks at every step; `NFSU1_STEP_LOCK=61`
  gives 61 at every step. With a fixed random seed, two runs give bit-identical logs of every car, through about
  30 collisions, for 3,087 steps (lock 60) and 3,099 steps (lock 61) from the green light, and the same logs at
  display caps 30 and 60. [run]
- **1/60 is not the Xbox's physics.** The Xbox stepped about 2/59.94 s (121-123 ticks). The step size reaches the
  integration directly and also the step-counted code (round-robin work every 8 / 32 / 60 steps). A 1/60 step is
  finer: on a straight the car accelerates 0.2-0.9 % less per sim second than with the Xbox's steps, and after the
  first contact the paths separate (section 3). A 1/60 step does not reproduce the Xbox's physics bit for bit; it is
  close in speed and acceleration.
- **Game speed.** Lock 60 = 1.0000 x wall time; lock 61 = 1.0167 x; the Xbox = 1.0157 x (its own 1.0167 factor
  minus its 59.94 Hz). Lock 61 is the closer one (0.1 % fast) and still bit-identical. [emu][run]
- **Not fixed by any step lock (outside the step):** the random seed (wall clock), the length of the race intro
  and countdown (a varying number of steps), and so the green-light moment. Section 4.

### Decisions for the owner

| # | Question | Options | Recommendation |
|---|---|---|---|
| 1 | Step for the 60 fps mode | **A. 61 ticks** (title's own step at an exact 60 Hz; 1.0167 x, Xbox 1.0157 x) / B. 60 ticks (exact 1/60, 1.0000 x, 1.6 % slower than the Xbox) / C. leave as today (wall-clock dt, not deterministic) | A, if 60 fps stays; it matches the game speed and keeps 60 fps bit-identical across runs |
| 2 | Xbox physics or 60 Hz physics | the 30 Hz lock (sibling session) reproduces the Xbox step; any 60 Hz lock is a different (finer) integration | if "as close to the original as possible" is the rule, the 30 Hz lock is the reference and 60 fps would need repeated frames (the owner ruled out in-between pictures) |
| 3 | Late frames | **slow motion** (the step waits; bit-identical; now) / catch up with immediate flips (needs a presenter or D3D change) / bigger steps (breaks the lock) | slow motion, plus a catch-up later if late frames are common outside load |
| 4 | Display cap 30 with a 60 Hz lock | the loop must stay at 60 Hz (done: the lock ignores the cap) and the presenter shows every other picture (not done: renderer file) | only if decision 1 is A or B |
| 5 | Seed | random (as the original) / `NFSU1_SEED` (test switch only) | keep random for players; the switch is for proofs |

## 1. The clock, confirmed

| Guest | What [code] |
|---|---|
| `sub_0004DF80` | main loop: `dt = elapsed(prev, now) * 0.001` s, then `sub_001410D0(dt)` (call at 0x4E03E); one call per loop = per presented frame |
| `sub_001410D0` | `t = dt * 1.0167 ([0x207AB4]) + carry [0x2CA430]`; clamp to `[unit, 3 * unit]` (unit `[0x1F8190]` = float 1/60 NTSC, `[0x1F84A8]` = 1/50 PAL; `[0x25314C]` = 3.0); `ticks = trunc(float(t * 3600 + 0.5))` (`sub_001408F0`) -> `[0x2CA428]`; `[0x253164]` = ticks / 3600 (float, `[0x1FB030]`); **carry = t - q / 4000 with q = round(ticks / 3600 * 4000)**, so the carry ties the 1/4000 s game clock, not the step, to `dt * 1.0167` |
| `sub_00141200` | `[0x2CA42C] += step; n = int(acc * 60), at least 1; [0x253144] += n` (60 Hz counter); `[0x2CA448] += round(step * 4000)` (game clock); `[0x2CA434]++` |
| `sub_00140980` | `[0x2CA43C]` = the step seconds for the world tick `sub_001319F0` |
| `sub_001412C0` | sim clocks: `[0x2CA444]` (4000 Hz, carries its remainder), `[0x25315C]` sim step count (reset at race start) |

Measured today (`NFSU1_STEP_TRACE=1`, unlocked, display cap 60, 600 race steps) [run]: 61 ticks 295, 60 ticks 245,
62 ticks 52, 63+ 8 (one step of 180 at a load hitch). So 41 % of steps sit on the 1/60 floor and the rest vary
with the host. At cap 30 the steps are about 122 ticks.

Rates against wall time (no wall-time measurement involved: steps x ticks per step) [emu, matches the run traces]:

| Mode | Ticks per step | Sim time (sum of steps) | Game clock `[0x2CA448]` |
|---|---|---|---|
| Xbox, 30 fps on its 59.94 Hz (dt 2/59.94) | 121 / 122 / 123 (30 / 40 / 30 %) | **1.0157 x** | 1.0167 x |
| today, perfect 60.00 Hz (dt 1/60) | 61 / 60 (78 / 22 %) | 1.0130 x | 1.0167 x |
| today, perfect 30.00 Hz | 121 / 122 / 123 | 1.0167 x | 1.0167 x |
| `NFSU1_STEP_LOCK=60` (dt 0 -> the floor) | 60 always | 1.0000 x | 1.0050 x |
| `NFSU1_STEP_LOCK=61` (dt = float `0x3C88F9FC`) | 61 always | 1.0167 x | 1.0200 x |

Whether a fixed 61 is reachable without changing the 1/3600 rounding: yes. The carry keeps `t - q/4000` bounded, so a
plain dt of 1/60 gives a 61/60 mix (1.0130 x). The dt whose `x 1.0167` is exactly 68/4000 s (float `0x3C88F9FC`,
0.01672076 s) keeps the carry at its boot value 0, so every step is 61 ticks: 10^6 steps in the emulation and every
traced step in the runs. [emu][run]

## 2. The prototype

`NFSU1_STEP_LOCK=60|61` wraps `sub_001410D0` and replaces only its dt argument; the title's arithmetic does the rest.
60: dt 0, the clamp gives the 1/60 floor at every step. 61: the constant dt above. The game advances one fixed step
per loop; the loop is paced by the 60 Hz vblank (flip interval 1). Under the lock `NFSU2_FPS_CAP=30` no longer slows
the loop (it would halve the game speed); halving the pictures shown is the presenter's job (decision 4).

**Late frames.** A loop that misses its vblank delays that step: the game runs slower for that frame and does not
catch up (slow motion). Chosen because it is the only choice that keeps every step identical without touching the
presenter or the title's D3D: the loop cannot run two world steps per frame (the step and the world tick are one
iteration of `sub_0004DF80`), and bigger steps are what the lock removes. The `[clock]` trace line counts late frames;
a catch-up would present immediately while behind (the runtime already flips a late frame at once, kernel_bridge.c
"immediate-when-late"), which needs a presenter-side counter of owed steps. The 30 Hz session paces this way already
(flips owed vs vblanks counted); the same could be added here.

Test aids, all opt-in (comment block above `sub_001410D0`):
- `NFSU1_STEP_SCRIPT="at:buttons:hold,..."`: pad 1 in a race by step **from the green light**; buttons as
  `RECOMP_PAD_SCRIPT` plus `sl`/`sr` (left stick full left/right). Applied in a wrapper of XInputGetState
  `sub_001ED1F7`, which the game calls on its own thread once per loop (`sub_00014940`), so a press lands on the same
  step in every run. It replaces the whole pad state; nothing is pressed before the green light.
- `NFSU1_CAR_LOG=<file>`: one line per step from the green light: step, race clock, the player's position and
  velocity (hex words, then floats and speed), then the position words of every car on the racers' list.
  Player = `[0x2C854C]` -> car object; position at +0x60, velocity at +0x70 (m/s). Found by watching memory
  (position change = velocity x time over 0.5 s, then the one global pointing at one of the four racers). The cars
  are linked through +0/+4 in race order.
- `NFSU1_SEED=<hex>`, `NFSU1_STEP_DT=<s>`, `NFSU1_STEP_TRACE=1`, `NFSU1_RAM_DUMP=<prefix>,<steps>`: section 4, 1.

Cost: one wrapper call per loop and one per pad read; the logs only when asked.

## 3. 1/60 against the Xbox's 1/30: what differs

From the code [code], with the effect [inferred] unless a run is cited:
- **Integration.** The world tick gets the step in seconds (`[0x2CA43C]`); the car classes (RigidBody, Wheel, Engine,
  DriveTrain, Aero, Suspension, `0x5AED0-0x80065`, pools set up in `sub_0007A770`) take it by argument. No fixed
  sub-stepping was found in the step's readers. So a car integrates in 1/60 s steps under the lock and in about
  1/30 s steps on the Xbox: explicit integration of springs, tyre forces and contacts gives different trajectories
  for the same input, usually small on a straight and larger in contacts and slides.
- **Step-counted work.** The sim step count `[0x25315C]` drives round-robin updates: `(n + 1) & 7` in `sub_00065EC0`
  (physics range), `% 32`, `% 8`, `% 60` in `sub_00037CF0`, `[0x2CA434] % 10` in `sub_0003DE90`,
  `[0x2CA434] & 3` in `sub_0012FEE0`. At 1/60 these run twice as often in real time as on the Xbox.
- **Frame-stamped code.** Readers of the 60 Hz counter `[0x253144]` (stamps such as `sub_00039030`, `sub_0008E7A0`,
  `sub_0004DD80`) advance by n = 1 or 2 per step, so they keep real time at both step sizes.
- **Timers.** Countdowns of the form `if (x > 0) x -= dt` overshoot by up to one step: finer at 1/60.
- **Camera and effects.** Linear `value += rate * dt` (camera `sub_00088A50`, `sub_0008C370`, `sub_00092100`,
  emitters `sub_000859B0`): the same in real time; the smoothing helpers `sub_0014E320`/`sub_0014E220` unverified.
- **Game clock.** `[0x2CA448]` rounds each step to 1/4000 s without a carry: 1/60 steps read 67 units (0.5 % fast).

Measured (same seed, full throttle from the green light, car speed against race time): see table 3.1.

Table 3.1 [run] (`T60`, `T61`, `TX30`: `NFSU1_SEED=1234ABCD`, the same grid slot, right trigger from the green light,
no steering; sim time = steps x ticks / 3600; distance from the start, in the ground plane). TX30 is the Xbox's step
sequence (constant dt 2/59.94 at the 30 fps cap: 121/122/123 ticks), not an Xbox.

| Sim time | 60 ticks (lock 60) | 61 ticks (lock 61) | Xbox steps (TX30) |
|---|---|---|---|
| 1.0 s | 3.624 m/s, 1.68 m | 3.618 m/s, 1.67 m | 3.739 m/s, 1.76 m |
| 3.0 s | 13.037 m/s, 18.46 m | 13.030 m/s, 18.43 m | 13.144 m/s, 18.79 m |
| 5.0 s | 18.201 m/s, 49.53 m | 18.186 m/s, 49.44 m | 18.283 m/s, 50.03 m |
| 6.9 s | 22.442 m/s, 88.38 m | 22.444 m/s, 88.23 m | 22.490 m/s, 88.97 m |

- Before the first contact (about 7.0 s in all three, a wall on the straight), the Xbox step accelerates a little
  harder per sim second: +0.05 to +0.12 m/s (0.2 to 3 %, largest at the launch (3.2 % at 1 s)), 0.6 m (0.7 %) further at 6.9 s.
  60 and 61 ticks agree within 0.02 m/s: the difference is the step size, not the rate.
- After contacts the paths separate (different bounce, different line); top speed over 20 s: 31.9 / 31.4 / 34.0 m/s,
  a consequence of the different paths, not of a different engine.
- Per real second the gaps add up with the rates: lock 60 runs 1.6 % behind the Xbox in sim time, lock 61 0.1 % ahead.
- What a player would notice [inferred]: lock 61 at 60 fps keeps the Xbox's game speed; the car's launch and
  collisions differ slightly from the Xbox in detail. AI and traffic were not compared separately (they are in the
  logs as positions).

## 4. What stays non-deterministic outside the step

- **Random seed.** `[0x2503E8]` is the game's random state (drawn through `sub_00123600` / `sub_00123620`).
  `sub_0004DBA0` (from `sub_0004DC30`) seeds it with `sub_00123A70(timer + 0x12345678, &state)` and records the seed
  in EA's replay stream. The grid slot and the AI/traffic start follow it: 6 different start states in 9 runs with a
  random seed; with `NFSU1_SEED=1234ABCD` the same start in 17 of 18 runs. The exception (a lock-60 run whose loop
  still ran at 30 Hz, before the lock ignored the cap) got another grid slot with the same seed, so something
  between the seeding and the grid also follows wall time or the vblank count [inferred]; not traced. [code][run]
- **Intro and countdown.** Flow 6 begins with a camera intro and a countdown whose length in steps varies even when
  locked (green light at race step 386-802 in our runs; it follows wall or audio time [inferred]). The green light is
  `[[0x273868] + 0x14]` turning non-zero (a race clock in 1/4000 s units, +40/+80 per 1/60 step); scripts and logs
  count from there. The green light falls at a varying sub-step phase, so the race clock's first value is 40, 80 or
  120.
- **Wall-clock reads on the step thread** (found by the 30 Hz session, 2026-12-14, its commit 4d77c8f; not
  reproduced here). The effect emitter `sub_000767A0` calls `sub_00077310` per new element, which draws from the
  shared RNG and adds a `sub_00123280` timestamp read (call at 0x77335) as the element's seed. Wall time then changes
  element lifetimes, so the number of later RNG draws drifts. In its runs the RNG state drifted (from step 171 or
  3496) while every car stayed identical; it fixed this by making the step thread's timestamp reads follow the steps.
  This session's car logs do not include the RNG state, and its races were shorter (about 3,100 steps), so the
  identical logs here do not exclude that drift. The same fix applies to the 60 Hz lock.
- **Remainders.** The step carry `[0x2CA430]` and the 60 Hz remainder `[0x2CA42C]` enter a race in a phase set by
  the menus. With a constant dt that is not on the floor (the Xbox-cadence test) the car diverged from step 6
  until both were zeroed at the race start (done in the locked and test modes). [run]

## 5. Evidence

All runs: lock60 build `wip/step-lock-60`, throttle-only or the steering script
`0:rt:3000,200:rt+sl:40,600:rt+sr:30,1000:lt:60,1060:rt:3000` (green-light steps), throwaway HOME, a clone of the disc
copy, one game at a time (the shared lock with the 30 Hz session), `NFSU1_SEED=1234ABCD` unless said. Logs in
`scratch/lock60-runs/<run>/` (`run.log`, `home/car.log`).

Determinism (car log: player position + velocity words and every listed car's position words, per green step):

| Compared | Steps (from the green light) | Result |
|---|---|---|
| lock 60, cap 60: S60a vs S60b vs V60a | 3,087 | bit-identical, all cars; about 30 contacts in the window (velocity jumps up to 23 m/s) |
| lock 60, cap 30 (U60c30) vs cap 60 (S60a, V60a) | 3,087 | bit-identical |
| lock 61, cap 60: S61a vs S61b | 3,099 | bit-identical |
| lock 61, cap 30 (V61c30) vs cap 60 (S61a) | 3,099 | bit-identical |
| Xbox step sequence (dt 2/59.94, cap 30): VX30a vs VX30b | 3,260 | bit-identical (after zeroing the remainders before the race's first step; before that fix: differed from step 0) |
| unlocked (today), fixed seed: SOFFa vs SOFFb | 3,100 | differ from step 0 (negative control: wall-clock dt) |
| lock 60, random seed: G60a vs G60b | 3,051 | differ from step 0 (different grid slot: the seed) |

Step sequences ([step] trace, first 600 race steps): lock 60: 600 x 60 ticks; lock 61: 600 x 61; Xbox sequence:
236 x 122, 182 x 121, 182 x 123, identical in both runs; unlocked at cap 60: 61 (49 %), 60 (41 %), 62 (9 %), 63+.

Game speed against wall time ([clock] lines, 600 steps each, in races) [run]: lock 60: step time 1.0000 x wall
(0.9998 in a window with 9 late frames), game clock 1.0050 x; lock 61: 1.0167 x (1.0165 with 9 late), game clock
1.0200 x; unlocked: 1.0131 to 1.0223 x (varies with the host). Late frames (loop over 1.5 vblanks): 24 in the whole
lock-60 run (boot, loads and race), so the lock lost about 0.4 s of game time over the run; the machine was shared
(load average 3-15), so these counts are not a performance claim. The 30 Hz session showed that a 300 ms host stall
in a race leaves its car log unchanged: wall time does not reach the simulation once the step is locked.

The HUD race timer: the 30 Hz session found it equals the sum of the steps (10.18 s over 300 steps of about 122 ticks),
so it runs at the sim rate: Xbox 1.0157 x, lock 61 1.0167 x, lock 60 1.0000 x wall (not checked in this session's
runs). The race object's clock `[[0x273868] + 0x14]` rounds each step to 1/100 s units (+40/+80) and runs 1.0050 x
(lock 60), 1.0199 x (lock 61), 1.0083 x (Xbox sequence).

## 6. Higher than 60 fps (out of scope; what it would break)

- A step per picture at 120 Hz is below the 1/60 floor: the clamp lifts it to 1/60 and the game runs at 2x speed.
- With a 60 Hz lock and a 120 Hz display, every picture would be shown twice (no gain), or the presenter would need
  in-between pictures, which the owner ruled out.
- Per-frame front-end animations and the n >= 1 rule of the 60 Hz counter (`sub_00141200`) would run at 2x.

## Files

- `engine/src/nfsu1_hooks.c`: wrappers of `sub_001410D0` (step), `sub_001ED1F7` (XInputGetState), `sub_0004DBA0`
  (seed); the flip-interval hook honours the lock.
- `engine/src/nfsu1_logic.c`, `engine/tests/nfsu1_logic_test.c`: step-script parser and tests (ctest).
- Run scripts and logs (not in the repo): `scratch/lock60-runs/` (`run.sh` takes the shared game lock; `cmp.py`
  compares car logs; `ticks3.py` emulates the step arithmetic).
