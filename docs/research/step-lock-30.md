# Research: the game's clock and the step lock at 30

**Version 0.2.6, 2026-12-27.** How the game makes its steps, what the Xbox did, and why the port's default step is the Xbox's. The code is
`games/nfsu/steplock.c`, its rules `nfsu1_lock_*` are in `games/nfsu/logic.c`. The summary with the results:
[log, "Game clock"](../PORTING-nfsu.md#game-clock-xbox-step-lock).

Marks: **[code]** read in the lifted code or in ours; **[log]** seen in a run; **[sim]** the game's arithmetic replayed with float32 rounding at its
stores; **[inferred]** concluded, not proven. No real Xbox was measured.

## 1. The clock in the game [code]

The main loop `sub_0004DF80` runs once per shown frame:

1. `dt = elapsed(prev, now) * 0.001`, the whole last iteration with its wait for the flip. The loop calls `sub_001410D0(dt)` at `0x4E03E`.
2. `sub_001410D0(dt)`, unless `[0x2CA14C]` is set (a recorded step stream is played back):
   - `t = dt * 1.0167 + carry`, with the factor at `0x207AB4` and the carry at `[0x2CA430]`;
   - `t` is limited to one to three units of 1/60 s (`0x1F8190`; 1/50 s on PAL, `0x1F84A8`);
   - `ticks = (int)(t * 3600 + 0.5)`, stored at `[0x2CA428]`;
   - `step = ticks / 3600`, stored at `[0x253164]`: the seconds the simulation reads;
   - `carry = t - (int)(step * 4000 + 0.5) / 4000`.
3. After the world update and the drawing, `sub_00141200` moves the game clock `[0x2CA448]` by `(int)(step * 4000 + 0.5)` (1/4000 s), and the 60 Hz
   counter `[0x253144]` by at least 1.

So there is one step per shown frame, and its size is the measured frame time times 1.0167. The carry is measured against the 1/4000 s clock, not
against the ticks. Therefore even a constant `dt` gives a changing pattern of ticks [sim].

## 2. What the Xbox did

- In a race the game asks for a flip every 2 vblanks, in the front end every vblank [code]. A console that never misses a vblank therefore needs
  2 x 1001/60000 s = 33.367 ms for a step [inferred].
- With that constant time the arithmetic gives `122 122 122 121 123 122 121 123 122 121 123 122 ...`, on average 122.000 ticks [sim].
- At 29.97 steps a second the simulation runs at **1.0157 times real time**, and the game clock at 1.0167 times [sim]. The Xbox's own game was about
  1.6 % ahead of the wall clock.

| Frame time given to the game | Ticks per step | Against the Xbox |
|---|---|---|
| **1001/30000 s, the port's choice** | 122 122 122 121 123 ... | the same sequence [sim] |
| 1/30 s | 122 122 121 123 121 123 ... | same average, other order |
| always 120 ticks | 120 | every step 1.67 % shorter |

The port gives the game the Xbox's frame time and lets the game's own code make the ticks. Small jitter on a real Xbox could swap single pairs
of 121 and 123 [inferred].

A Mac display runs at 60.00 Hz, not 59.94. So the port makes 30.00 steps a second, and the simulation runs at 1.0167 times wall time, 0.1 % faster
than an Xbox. With `RECOMP_PRESENT=free` the vblank is 59.94 Hz and the speed is exact, but a picture is shown twice every 16.7 s.

## 3. How the lock works

- **Step.** The hook on `sub_001410D0` replaces its argument with the game's last flip interval in NTSC vblanks. Playback of a recorded stream is
  left alone.
- **Pacing.** The step, the drawing and the flip are one iteration, so game speed is loop rate times step. The lock therefore owns the flip
  interval. The vblank hook counts display time. A picture that is due or late flips at the next vblank, any other at the game's own interval.
- **A slow Mac.** Late frames are followed by one-vblank flips until the steps owed are shown. Each is one full step, so the race stays the same and
  keeps the wall clock. More than 4 steps behind is given up and logged: the game waits there. Bigger steps would change the race.
- **`RECOMP_VBLANK_HZ=120`** is counted (twice the vblanks per step) but was not tested.

**The player's car** [log]. `[0x2C854C]` points to the car's rigid body: `+0x60` position, `+0x70` velocity (m/s), `+0x80` angular velocity, `+0x90`
orientation. The bodies are linked through `+0`; a Quick Race with 4 racers lists 8. Velocity times step equals the motion to 0.6 %.

## 4. The race is the same in every run

With the lock, a fixed seed and the controller read on the game's thread, two runs give the same race word for word: all 8 cars, the clock and
the random state. The numbers are in the [log](../PORTING-nfsu.md#game-clock-xbox-step-lock). What had to be right for it:

1. **The carry.** Its value at the race start depends on how many steps the menus ran. It is zeroed before a race's first step.
2. **The random seed.** `sub_0004DBA0` seeds the random state `[0x2503E8]` from the wall clock, and the starting place on the grid follows it. This
   is the original behaviour and stays. `NFSU1_SEED=<hex>` replaces the seed for a proof.
3. **The controller.** A press by wall time lands one step early or late. `NFSU1_PAD_STEPS` writes into what `XInputGetState` (`sub_001ED1F7`)
   returns, once per step on the game's thread. A wall-timed press that reaches the race also breaks the comparison.
4. **The effects.** Each new effect element takes a seed from the random state plus the wall clock (`sub_00077310`). The clock changes how long
   elements live, so how many random numbers are drawn. The random state drifted, though no car changed [log]. The step clock (section 9) ends that.

A stall of 300 ms in the Mac changes nothing: wall time does not reach the physics [log].

Without the lock, the frame time given to the game varied between 3 and 205 ms, and two runs differed from the first step [log].

## 5. Game speed against the wall clock

The race timer on the screen is the sum of the steps: 10.18 s on the display for 300 steps [log].

| Run | Game time per wall time | Steps a second |
|---|---|---|
| lock, the Mac keeps up | 1.0154 to 1.0171 | 29.96 to 30.01 |
| lock, very busy Mac | 0.9393 to 0.9990 | 27.72 to 29.48 |
| no lock | 0.9841 to 0.9855 | 29.11 to 29.16 |
| Xbox at a steady 30 fps [sim] | 1.0157 | 29.97 |

On a very busy Mac the game waits after a stall of more than 4 steps. It never jumps, and each step stays the Xbox's.

## 6. What a higher frame rate would break

- **One step per frame** [code]. With a fixed step, a loop at 60 runs the game at twice the speed.
- **The smallest step** is 1/60 s. At 120 fps every step would be lifted to it: twice the speed.
- **The 60 Hz counter** moves by at least 1 per step, so it runs ahead above 60 steps a second.
- **Work counted in steps.** The step count `[0x25315C]` spreads work over steps: `(n+1)&7` in `sub_00065EC0`, `%32`, `%8` and `%60` in `sub_00037CF0`. More
  steps a second do that work more often than on the Xbox.
- **Menu animations** move once per frame [inferred].

Pictures between two steps would avoid this, but they are invented frames, so the port does not make them. The 60 choice:
[step-lock-60.md](step-lock-60.md).

## Files and how to reproduce

`games/nfsu/steplock.c`, `games/nfsu/logic.c` (`nfsu1_lock_*`), `games/nfsu/hooks.c` (`sub_001410D0`, `sub_00123280`, `sub_0004DBA0`, `sub_001ED1F7`,
`sub_001235A0`, the vblank and Swap hooks), `games/nfsu/tests/test_nfsu_logic.c`.

A proof run: `NFSU1_SEED=1234ABCD`, `NFSU1_STEP_LOG=<file>`, `NFSU1_PAD_STEPS="0:rt:1400,150:rt+left:40,300:rt+right:30"`, and `RECOMP_PAD_SCRIPT` for the
menus. Compare two logs on the part before `|`, from the green light on (field `g`). The other tools are in the header of `games/nfsu/steplock.c`.

## 9. The step clock: every reader of the counter

`sub_00123280` returns the low 32 bits of the time-stamp counter, scaled to 733.33 MHz. It has 61 call sites [code]. `NFSU1_PROBE=1` shows which run
in a race, and on which thread [log].

The step clock changes only the reads that feed game state, in a race (flow 6), on the step thread. They get
`base + vblanks of steps x 12,233,333 + n`. Here `n` is the number of such reads in the step so far, and `base` is the real counter at the race's first
such read. `NFSU1_STEP_CLOCK=0` turns it off.

| Reader (return address) | Function | What the value does | In a race | Step clock |
|---|---|---|---|---|
| `0x7733C` | `sub_00077310` | seed of an effect element | step thread | **follows the steps** |
| `0xFBD40`, `0xFBD61` | `sub_000FBD10` (object `[0x2BEF9C]`) | ms since the last frame, stamp | step thread | follows |
| `0x11127F` | `sub_00110FC0` | stamp at +0x238 | step thread | follows |
| `0x111C07`, `0x111FF3`, `0x11200B` | `sub_00111990`, `sub_00111FE0` | timers at +0xD4 and +0xD8 of a timed blend [inferred: picture or sound] | step thread | follows |
| `0x1142B6` | `sub_001142A0` | stamp at +0x7C | step thread | follows |
| `0x1157EB`, `0x115803` | `sub_001157E0` | ms since the last frame, stamp | step thread | follows |
| `0x116A21` | `sub_001168D0` | start stamp at +0x294 of a timed item | step thread | follows |
| `0x4DFA7`, `0x4E1BD` | `sub_0004DF80` | statistics that nothing reads | step thread | real |
| `0x4DF91`, `0x4E02C`, `0x4E04C` | `sub_0004DF80` | the measured frame time | step thread | real: the lock replaces it |
| `0x13B4A`, `0x14208` | `sub_00013B30` | times itself, not read | step thread | real |
| `0x79DFF`, `0x79E1B`, `0x11BE56`, `0x11BE89`, `0x11C03C`, `0x11C08F`, `0x11CA27`, `0x11CA66`, `0x11CAF0`, `0x14906A`, `0x149075` | `sub_00079C70`, `sub_0011BE50`, `sub_0011C030`, `sub_0011CA20`, `sub_00148FD0` | statistics that nothing reads | step thread | real |
| `0x2FDB7`, `0x4BC2A`, `0x4E545`, `0x79C7C`, `0x7CFA6`, `0x7D709`, `0x111E3D` | various | overwritten unused | step thread | real |
| `0x2B6B4` to `0x2B84E` (7), `0x2A7B8` | `sub_0002B500`, `sub_0002A770` | order of file reads [inferred] | step and other threads | real: they come when a read ends, so counting them would shift the others |
| `0x2F1A6`, `0x2F1AD` | `sub_0002F0E0` | a waiting loop of the replay | not seen | real: on a step clock it would spin |
| `0x4DBCD` | `sub_0004DBA0` | the race seed | before the race | real, as in the original |
| `0xFC06A`, `0xFC0E8`, `0xFC122`, `0xFCCD2`, `0x111612`, `0x1116E4`, `0x117B07`, `0x117B29`, `0x11BD77`, `0x11BDC2`, `0x11C3F2`, `0x13B841`, `0x1413ED` | various | sound fades [inferred], start stamps, statistics | not seen | real |

Menus, movies and loading never use the step clock. Sound runs on its own threads with the real counter. The race timer comes from the steps, not from this
counter.

**Open.** The readers of the stamps at +0x294, +0x238 and +0x7C were not found. No other function that reads the counter touches those places. When a race
ends, the real counter is ahead of the step clock by the race's delay, so one difference taken across that point jumps once.
