# Third-party notices

NFS Underground for Mac (GPL-3.0-or-later, `LICENSE`) is built on the work below. The installer ships each one's license text in
`Contents/Resources/kit/licenses/`.

| Project | What it gives | Where | License |
|---|---|---|---|
| [nfsu1-sw](https://github.com/antoxa2584x/nfsu1-sw) by antoxa2584x | how the game is recompiled, and the lifter and runtime fixes in `engine/xboxrecomp`. The hooks (`engine/src/nfsu1_*.c`) and the seed notes were rewritten here in 2026 and are MIT | `engine/` (at `d597e08f`), the kit | no license file upstream; what remains is used here under this project's GPL-3.0-or-later, with credit (see `NOTICE`) |
| [nfsu2-ios](https://github.com/myUdav4iik/nfsu2-ios) by myUdav4iik | the Apple host (`engine/src/apple`); the Metal renderer that came with it was replaced by our own in 2026-12 | `engine/` (from `85d2cbf`), the kit's objects | no license file upstream; as above |
| [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) by sp00nz | the Xbox lifter (Python) and runtime: kernel, audio, input, USB | the kit's `lift/` and libraries | MIT |
| [xemu](https://github.com/xemu-project/xemu) | the APU (MCPX audio) and its type shim inside xboxrecomp | the kit's libraries (relinked on the player's Mac) | LGPL-2.1-or-later |
| [NFSU2Deadware](https://github.com/LeoDeadware/NFSU2Deadware) by LeoDeadware | the start of the Mac engine work; its Metal changes are kept as applied in the patch history (the engine no longer holds their code) | `docs/upstream-patches/0003`, `0004`, `0007` (via the NFS Underground 2 port) | MIT |
| [reUndr-ps5](https://github.com/bystritskiy/reUndr-ps5) by bystritskiy | the disc check by section digests (the reference values) | `mac/xbe_check.py` (written for this port) | MIT |
| [Dear ImGui](https://github.com/ocornut/imgui) 1.92.9 by Omar Cornut | the settings overlay's drawing, Metal backend | `overlay/third_party/imgui` | MIT |
| [nfsu1-android](https://github.com/cherepavel/nfsu1-android) by cherepavel | ideas behind the timer watchdog, R3 next song, the flip-retire read under the interrupt locks, the KeSetTimer race fix and the 16:9 race HUD (our hooks are written from scratch; the interrupt-hold, KeSetTimer and PulseEvent fixes in `engine/xboxrecomp` came via nfsu1-sw) | `engine/src/nfsu1_hooks.c`, `nfsu1_host.c`, `engine/xboxrecomp/src/kernel` | GPL-3.0-or-later (as stated in their README) |
| [Roboto](https://fonts.google.com/specimen/Roboto) Medium | the settings overlay's font, compiled in | `overlay/fonts` | Apache-2.0 |
| [Capstone](https://github.com/capstone-engine/capstone) | the x86 disassembler the lifter uses | the kit's `py/capstone` | BSD-3-Clause |
| [SDL3](https://github.com/libsdl-org/SDL) 3.4.16 | window, input, gamepads, sound | `libSDL3.dylib` | Zlib |
| [sdl2-compat](https://github.com/libsdl-org/sdl2-compat) 2.32.74 | SDL2's API on SDL3 (the runtime is written against SDL2) | `libSDL2-2.0.0.dylib` | Zlib |
