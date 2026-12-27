# Architecture

How the port works. Building it: [Development](development.md). Facts about the game: [game notes](games/nfsu.md).

## In short

The game's program, `default.xbe`, is x86 code written for the Xbox. The installer translates it once into C and compiles
it for your Mac. The download holds none of the game. A runtime answers what the program asks of the console: files,
threads, saves, timers, graphics, sound and controllers. The memory layout is the Xbox's own, so the game's pointers work
unchanged. Hand-written code wraps a few dozen of the game's functions.

## From your disc to the app

Once, when the player installs:

```mermaid
flowchart LR
    ISO["disc image<br/>(Xbox, USA)"] -->|"check, copy"| GAME["the disc's files"]
    GAME -->|"default.xbe"| RC["translator<br/>(Python, Capstone)"]
    RC --> SRC["the program as C"]
    SRC --> CLANG["clang<br/>(Command Line Tools)"]
    KIT["from the installer: runtime,<br/>settings menu, SDL"] --> CLANG
    CLANG --> APP["the app"]
    GAME -->|"title picture"| APP
```

## While you play

```mermaid
flowchart TB
    INPUT["main thread:<br/>window, keyboard, controllers (SDL)"] --> MENU["settings menu"]
    INPUT --> PAD["controller (USB pad)"]
    PAD --> CODE["the game's program<br/>and hand-written parts"]
    CODE --> SYS["system: files, threads, time, saves"]
    CODE --> GFX["graphics command lists"]
    CODE --> SND["audio chip, then SDL"]
    GFX --> MTL["Metal renderer and picture effects"]
    MTL --> SCREEN["screen"]
    MENU -->|"drawn over the frame"| MTL
```

## Parts

| Part | Where | What it does |
|---|---|---|
| Translator | `engine/xboxrecomp/tools/` | finds the program's functions and writes each as C |
| System | `engine/xboxrecomp/src/kernel/`, `engine/src/apple/` | the Xbox kernel on macOS; the window and the player folder |
| Graphics | `engine/xboxrecomp/src/nv2a_metal/` | reads the Xbox graphics chip's command lists and draws them with Metal |
| Sound | `engine/xboxrecomp/src/apu/` | the Xbox audio chip (code from xemu), played through SDL |
| Game code | `games/nfsu/` | hooks, step lock, settings table, pause |
| Settings menu | `overlay/`, `games/nfsu/options.cpp` | the menu over the game |
| Installer | `installer/`, `mac/` | the installer app and the steps it runs |

The files listed in `kit.lock` are the porting kit's and are the same in every port.

## Different from the console

- **Speed:** each race step gets the Xbox's own frame time, and steps are paced to a 60 Hz clock. That gives 30.00 steps
  a second, 0.1 % faster than an Xbox.
- **Picture:** higher resolution, a wider shape, and optional effects.
- **Added:** the settings menu and five rows in the game's Options > Camera.
- **Not exact:** room echo in the sound is not computed.
