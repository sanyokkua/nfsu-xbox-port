# Research: Frame Rate 60

**Version 0.2.6, 2026-12-27.** What the Frame Rate choice 60 (`NFSU1_FPS60=1`) does to the game, and why it is off by default. The clock itself:
[step-lock-30.md](step-lock-30.md). The code: `games/nfsu/steplock.c`, mode 61.

Marks: **[code]** read in the lifted code; **[run]** seen in a logged run; **[sim]** the game's arithmetic replayed; **[inferred]** concluded, not
proven.

## Summary

- At 60 every step is **61 ticks** of 1/3600 s. At 30 the Xbox's steps are 121 to 123.
- The game speed is right: 1.0167 times wall time, on an Xbox 1.0157 times.
- Two runs with the same seed and the same input give the same race, word for word.
- **It is not the Xbox's physics.** A shorter step gives slightly other results: 1 to 3 % in the car's motion, and other results after each contact.
  So 30 stays the default.

## 1. Why 61 ticks

The game multiplies the frame time by 1.0167, adds a carry, and rounds to ticks. The carry follows the 1/4000 s game clock. A plain 1/60 s therefore gives
a mix of 60 and 61 ticks.

The port gives the game 0.01672076 s (float `0x3C88F9FC`). Times 1.0167 this is exactly 68/4000 s, so the carry stays 0 and every step has 61
ticks: 10^6 steps in the replay of the arithmetic, and every step in the runs [sim][run].

| Mode | Ticks per step | Simulation per wall time | Game clock `[0x2CA448]` |
|---|---|---|---|
| Xbox, 30 fps at 59.94 Hz | 121, 122, 123 (30, 40, 30 %) | **1.0157** | 1.0167 |
| 1/60 s given as it is | 61, 60 (78, 22 %) | 1.0130 | 1.0167 |
| always 60 ticks | 60 | 1.0000 | 1.0050 |
| **always 61 ticks, the port's 60** | 61 | 1.0167 | 1.0200 |

60 ticks would run 1.6 % slower than the Xbox. 61 ticks are only 0.1 % faster.

## 3. What differs from the Xbox

From the code [code], the effect [inferred] unless a run is named:

- **Motion.** The world gets the step in seconds, and the car's parts (body, wheels, engine, suspension, `0x5AED0-0x80065`) use it once per step. No
  fixed smaller step was found inside. Springs, tyres and contacts give other results with a shorter step.
- **Work counted in steps** (`[0x25315C]`, `[0x2CA434]`) runs twice as often in real time: `(n + 1) & 7` in `sub_00065EC0`, `% 32`, `% 8` and `% 60` in
  `sub_00037CF0`, `% 10` in `sub_0003DE90`, `& 3` in `sub_0012FEE0`.
- **The 60 Hz counter** `[0x253144]` keeps real time at both step sizes.
- **Countdowns** end up to one step late, so they are finer at 60.
- **Camera and effects** that add `rate * dt` are the same in real time. The two smoothing functions `sub_0014E320` and `sub_0014E220` were not checked.

Full throttle from the green light, same seed, no steering [run]. The last column has the Xbox's step sequence in the port, not a real Xbox:

| Simulated time | 60 ticks | 61 ticks | Xbox steps |
|---|---|---|---|
| 1.0 s | 3.624 m/s, 1.68 m | 3.618 m/s, 1.67 m | 3.739 m/s, 1.76 m |
| 3.0 s | 13.037 m/s, 18.46 m | 13.030 m/s, 18.43 m | 13.144 m/s, 18.79 m |
| 5.0 s | 18.201 m/s, 49.53 m | 18.186 m/s, 49.44 m | 18.283 m/s, 50.03 m |
| 6.9 s | 22.442 m/s, 88.38 m | 22.444 m/s, 88.23 m | 22.490 m/s, 88.97 m |

- Before the first contact the Xbox's step accelerates a little harder: 3.2 % at 1 s, 0.2 % at 6.9 s. The car is then 0.7 % farther.
- 60 and 61 ticks agree within 0.02 m/s. So the step's size makes the difference, not the rate.
- After a contact the paths separate, and the later speeds follow the other line.
- Opponents and traffic were not compared on their own.

## 4. What the step does not fix

- **The random seed** comes from the wall clock, as in the original. The starting place on the grid follows it.
- **The intro and the countdown** have a changing number of steps: the green light came at race step 386 to 802. The green light is `[[0x273868] + 0x14]`
  turning non-zero. Scripts and logs count from there.
- **Clock reads on the step's thread** made the random state drift. The step clock ([step-lock-30.md](step-lock-30.md), section 9) works at 60 too.

## 5. Evidence

- Two runs at 60: identical over 10,362 steps, every car and the random state [run].
- About 30 contacts lie in the first 3,099 steps; those are identical too [run].
- With the wall-clock step and the same seed, two runs differ from the first step [run]. So the comparison can fail.
- 600 steps ran at 1.0167 times wall time [run].

## 6. Higher than 60

- A step per picture at 120 Hz is shorter than 1/60 s. The game lifts it to 1/60 s and runs at twice the speed.
- With a step at 60 and a display at 120, each picture would be shown twice: nothing gained. Pictures between two steps would be invented, so the port
  does not make them.
- Menu animations and the 60 Hz counter would also run at twice the speed.
