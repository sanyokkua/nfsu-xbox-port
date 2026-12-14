# engine/

The runtime of the NFS Underground (Xbox) port for macOS: the lifted game code is built against the vendored
`xboxrecomp/` toolkit (MIT) and the Metal renderer. Where it came from: [`../docs/upstream-patches/README.md`](../docs/upstream-patches/README.md).
The repository's `README.md` and `tools/` cover building and running it; no game data is included.

| Path | What |
|---|---|
| `src/nfsu1_main.c` | boot and runtime defaults |
| `src/nfsu1_hooks.c` | hand-written overrides of lifted functions (D3D, DirectSound, CRT, widescreen, autoload); the one file regen.sh scans |
| `src/nfsu1_options_game.c` | Options > Camera rows and `nfsu1x_options.txt` |
| `src/nfsu1_host.c` | save search, timer watchdog, R3 next song |
| `src/apple/` | the macOS host: window, menu, pads, player folder, paths |
| `src/overlay/` | this port's table and pad mapping for the settings overlay (`../overlay`) |
| `config/seed_functions.json` | entry points the static pass cannot see |
| `xboxrecomp/` | the toolkit with this port's changes: NV2A renderers (Metal, Vulkan, OpenGL), SDL audio, kernel, platform layer |
| `tools/regen.sh` | XBE to lifted C (`gen/`, never committed) |
| `docs/NFSU1_SW_AGENT_NOTES.md` | the upstream project's engineering notes (history; it also describes Switch and Linux hosts that are no longer in this tree) |

Build: `../tools/build_release.sh`.
