# How engine/ was made

`engine/` is [antoxa2584x/nfsu1-sw](https://github.com/antoxa2584x/nfsu1-sw) at `d597e08f` (v0.4.0) with
these patches applied in order (`git am`), imported on 2026-11-19 so that the port builds from this repository alone. Later
changes to `engine/` are in this repository's git history.

- `0001`: `tools/regen.sh` writes the XBE parser's analysis JSON before the disassembly (from nfsu2-ios).
- `0002`: the Apple host (`src/apple/`) and the Metal renderer (`xboxrecomp/src/nv2a_metal/`) of
  [myUdav4iik/nfsu2-ios](https://github.com/myUdav4iik/nfsu2-ios) `85d2cbf`: its generic changes over nfsu2-sw (`git diff
  d3bbc30 85d2cbf`, no iOS-only files), with NFSU1's entry point kept in `src/main.c`.
- `0003`, `0004`: NFSU2Deadware's (LeoDeadware, MIT) macOS baseline and Metal-only build, without their `CMakeLists.txt` and
  `src/main.c` hunks (written by hand into 0002). Nothing of their text is left in the tree: on 2026-12-14 each surviving
  piece (the `NFSU2_SMOKE_SECONDS` smoke timer, the OpenGL-host guard in `apple_main.c`, the `c++` / `stdc++` link choice for
  `xbox_nv2a_vk`, the `XBOXRECOMP_D3D8_NULL` switch, the skipped OpenSSL link on Apple, and the no-OpenGL-renderer rule for a
  Metal-only build) was rewritten from its facts (names, values, order) with the same behaviour. What is not an expression
  of anyone: the `-O2` option and the `NFSU2_SMOKE_SECONDS` variable name. The patch files stay as the record of the history.
- `0005`: the window title.
- `0006`: a first Settings window (Cmd+,); replaced by 0007's menu.
- `0007`: the engine changes of the [NFS Underground 2 port](https://github.com/sanyokkua/nfsu2-xbox-port) v0.1.0 that don't
  hook NFSU2's own code (NFSU2Deadware's Metal effects, pacing, mip chains and 4x scale; the overlay settings menu; the player
  folder), with NFSU1's options table and Options > Camera rows on Metal. Without `third_party/` (Dear ImGui 1.92.9
  and Roboto Medium, copied unchanged from the NFS Underground 2 port's `engine/third_party`).

Hooks: the hand-written game files of nfsu1-sw (`recomp_manual.c`, `main.c`, `nfsu1_extras.c`) and the seed notes were removed and rewritten from a fact sheet on 2026-12-14 (`engine/src/nfsu1_hooks.c`, `nfsu1_main.c`, `nfsu1_options_game.c`, `nfsu1_host.c`, MIT). The patches above still contain the old files and are the record of the history, not a source for the new code. The ideas of the timer watchdog, R3 next song, the flip-retire read under the interrupt locks, the KeSetTimer race fix and the 16:9 racing HUD came from cherepavel's nfsu1-android (see NOTICE).

The upstream agent notes (`CLAUDE.md` of nfsu1-sw) were deleted on 2026-12-14; the facts still needed are in `docs/PORTING.md` section 3f.

The Switch-only code of nfsu1-sw (libnx glue, SaltyNX, the loading screen, the pad reader, the NRO build, and the `__SWITCH__` blocks of the runtime) was removed on 2026-12-14; the patches above still show it.

## The picture effects were replaced (2026-12-14)

History: the Metal picture effects and renderer parts that `0007` carried from NFSU2Deadware (gamma, bloom, ambient
occlusion, FXAA, render scale and square pixels, the DXT mip upload, the 16:10 crop, present pacing with the fine timer wait and
the phase lock, the vblank period, the vertex coverage snap, the polygon offset, the early cube-face refresh, the invariant
positions and the frame-time metric) were removed and written again from a description of their behaviour (`nv2a_post.m`,
`nv2a_frametime.c`, parts of `nv2a_metal.m`, `nv2a_metal_msl.c` and `kernel_bridge.c`; MIT, our own). The first writer saw the
marked borrowed blocks while compiling the tree; an independent review found some of them still present. Those blocks are now
excised, and the parts that came out (early cube-face refresh, DXT mip chains and the mip/sampler policy, the crop copy, the FPS
counter, some dump and log helpers) are being rewritten from fact sheets by a writer who has not seen them; until then they are
stubs and the features are off. The
texture replacement hook and the opt-in depth/upload/lazy-depth switches were dropped. The hunks of `0007` for those parts no
longer match the code and are kept only as history. Still from NFSU2Deadware's patches: the diagnostics (`RECOMP_DRAW_STATS`
pass statistics, `RECOMP_PASS_TRACE`, `NFSU2_TEXFLIP`), the motion-blur skip and the after-vblank DPC hook.
