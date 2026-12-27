# Game notes: Need for Speed: Underground (Xbox)

Facts about this game for developers and AI agents. How each was found: [the log](../PORTING-nfsu.md).

## The game

| | |
|---|---|
| Developer, publisher | EA Black Box, Electronic Arts |
| Year | 2003 ([Wikipedia](https://en.wikipedia.org/wiki/Need_for_Speed:_Underground)) |
| Engine | EA Black Box engine (porting kit: `docs/engines/nfs-blackbox.md`) |
| Original picture and speed | 640x480; races run one step every two NTSC vblanks, about 30 a second |
| Files the port uses | `default.xbe` (the program) and the folders `CARS`, `FRONTEND`, `GLOBAL`, `LANGUAGES`, `MEMCARD`, `MOVIES`, `SOUND` and `TRACKS` |

## Supported discs

| Version | Works | Program | SHA-1 of the program |
|---|---|---|---|
| Xbox, USA, title id `0x45410047` | yes | `default.xbe` | `d40fce49a0a4eb98995ba5f745faafc0c7b39449` (the disc image used here; its `.text` was changed by the tool that made the image) |
| European edition | no | another program | |

The digest of the whole file is not a test: some image tools change a few bytes of the program. The installer compares the title
id and the digests of the program's sections ([`games/nfsu/game.json`](../../games/nfsu/game.json), `mac/xbe_check.py`).

## What is special in this game

- **Clock.** The game takes one step per frame, with the time of the previous frame times 1.0167 (plus a rounding rest, in ticks). The port gives it the Xbox's flip
  interval in NTSC vblanks ([research](../research/step-lock-30.md)).
- **Frame Rate 60** makes the step 61 ticks instead of 121 to 123. It is a Tweak, off by default ([research](../research/step-lock-60.md)). There is no 120 fps: the game
  takes steps of at least 1/60 s.
- **Aspect Ratio.** In races a wide picture keeps the full 4:3 height and shows more at the sides; the 3D menus are cut at the top and bottom instead. The port widens the view and moves the race
  display to the edges itself.
- **Own Options rows.** Resolution Scale, Anti-Aliasing, Anisotropic Filtering, Square Pixels and Car Reflections are also in the
  game's Options > Camera.
- **Saves:** `saves/xboxrecomp/UDATA` and `TDATA`.
- **Settings files:** `player/settings.ini` and `player/nfsu1x_options.txt` (the Options > Camera rows).

## Traps

| What happens | Why | What to do |
|---|---|---|
| Two runs reach different races | The grid and the opponents come from a random state seeded by the clock, and menu presses go by wall time | `NFSU1_SEED` and a low Resolution Scale; compare from race step 0 |
| Start before the green light opens the pause menu and moves the green light | The game can pause in its intro | Send Start only while the race clock runs |
| Start in the last 2 s of a drag race with a blown engine does nothing | The game ignores it while its clock runs | Nothing; the settings menu does not pause there |
| Addresses of Underground 2 do not work here | Same engine, another program | Find the function by the shape of its code |

## Addresses and hooks

Valid only for the program above. How we know: read in the code, or seen in a run. More in the
[research](../research/step-lock-30.md) and in `games/nfsu/hooks.c`.

| What | Address | How we know |
|---|---|---|
| Main loop, one pass per frame | `sub_0004DF80` | read in the code |
| Game step, takes the frame time | `sub_001410D0` | read in the code |
| Game flow (3 front end, 4 loading, 6 racing) | `0x283434` | seen in a run |
| Race clock, stops in the pause menu | `[0x273868] + 0x14` | seen in a run |
| Player car's rigid body | `[0x2C854C]` | seen in a run |
| Random state | `0x2503E8` | read in the code |
| Controller read, `XInputGetState` | `sub_001ED1F7` | read in the code |
| Projection | `sub_00018E60` | read in the code |
| Public Swap of the graphics library | `sub_001CF6C0` | read in the code |
| Scenery detail size; car detail table | `sub_0004C0E0`; `0x2047F4` | read in the code |
| Options > Camera setup | `sub_000C2A70` | read in the code |

## Fixes

| Problem | Cause | Fix | Log |
|---|---|---|---|
| x87 80-bit values loaded wrong | lifter | the whole 80-bit value is read, then converted to `double` | [3b](../PORTING-nfsu.md#3b-lifter-x87-80-bit-operands) |
| Road and floor missing near the camera | the renderer's clip-range cull | depth handled as on the Xbox | [log](../PORTING-nfsu.md#missing-road-and-floor-near-the-camera-clip-range-cull-depth) |
| Races changed with the Mac's frame rate | the step took the Mac's frame time | Xbox step lock | [log](../PORTING-nfsu.md#game-clock-xbox-step-lock) |
| Race display cut off on 16:10 | the picture was zoomed to fill the screen | the game draws in the chosen shape | [log](../PORTING-nfsu.md#picture-shape-drawn-at-43-169-or-the-screens-shape-never-cut) |
| Hard light and dark bands on the road | ambient occlusion | it is not in the menu and stays off | [log](../PORTING-nfsu.md#no-ambient-occlusion) |
| A movie could stand still for ever | the sound chip reported a voice that had just been switched on | the voice is looked at again before the report | [log](../PORTING-nfsu.md#a-movie-could-stand-still-for-ever) |
