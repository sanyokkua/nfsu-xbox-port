#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The porting kit authors
#
# Compiles every source of the overlay with -Wall -Wextra -Werror, links the Metal backend with the SDL2 adapter, and
# builds and runs the headless tests. Needs clang++ and SDL2 (BREW_PREFIX, default /opt/homebrew; this port also takes
# its own copy through SDL2_INCLUDE and SDL2_LIB).
# Port change: the Vulkan backend and the SDL3 adapter are not part of this port, so their steps are gone.
# Usage: tests/compile_check.sh [build dir]        (default: a new folder in $TMPDIR)
set -eu

HERE=$(cd "$(dirname "$0")/.." && pwd)
BUILD=${1:-$(mktemp -d "${TMPDIR:-/tmp}/overlay_check.XXXXXX")}
BREW=${BREW_PREFIX:-/opt/homebrew}
SDL2_INC=${SDL2_INCLUDE:-$BREW/include/SDL2}
SDL2_LIBDIR=${SDL2_LIB:-$BREW/lib}
IMGUI=$HERE/third_party/imgui
GEN=$BUILD/generated
mkdir -p "$BUILD" "$GEN"

WARN="-std=c++17 -Wall -Wextra -Werror"
OURS="-I$HERE -I$IMGUI -I$IMGUI/backends -I$GEN"
step() { printf '%s\n' "== $*"; }

step "font: overlay_font.inc from Roboto-Medium.ttf"
od -An -v -tx1 "$HERE/fonts/Roboto-Medium.ttf" | sed 's/ \([0-9a-f][0-9a-f]\)/0x\1,/g' > "$GEN/overlay_font.inc"

# ---- our sources, one by one, with warnings as errors ----
cc() {   # cc <name> <flags...> -- <source>
  name=$1; shift
  step "compile $name"
  clang++ $WARN "$@"
}
for src in core/overlay_core.cpp core/overlay_draw.cpp input/input_map.cpp input/consoles.cpp example_options.cpp; do
  cc "$src" $OURS -DOVERLAY_PREFIX='"CHECK"' -c "$HERE/$src" -o "$BUILD/$(basename "$src").o"
done
cc core/draw_imgui.cpp $OURS -c "$HERE/core/draw_imgui.cpp" -o "$BUILD/draw_imgui.o"
cc sdl/overlay_sdl2.cpp $OURS -I$SDL2_INC -c "$HERE/sdl/overlay_sdl2.cpp" -o "$BUILD/overlay_sdl2.o"
step "compile metal/overlay_metal.mm"
clang++ $WARN -fobjc-arc -x objective-c++ $OURS -c "$HERE/metal/overlay_metal.mm" -o "$BUILD/overlay_metal.o"
step "compile tests/link_stub.cpp"
clang++ $WARN $OURS -c "$HERE/tests/link_stub.cpp" -o "$BUILD/link_stub.o"

# ---- Dear ImGui and its backends (vendored: no -Werror) ----
for f in imgui imgui_draw imgui_tables imgui_widgets; do
  step "compile third_party/imgui/$f.cpp"
  clang++ -std=c++17 -c "$IMGUI/$f.cpp" -o "$BUILD/$f.o"
done
step "compile imgui_impl_metal.mm"
clang++ -std=c++17 -Wno-deprecated-declarations -fobjc-arc -x objective-c++ -I$IMGUI -c "$IMGUI/backends/imgui_impl_metal.mm" -o "$BUILD/imgui_impl_metal.o"

# ---- every backend with every SDL adapter must link ----
CORE="$BUILD/overlay_core.cpp.o $BUILD/overlay_draw.cpp.o $BUILD/input_map.cpp.o $BUILD/consoles.cpp.o $BUILD/example_options.cpp.o $BUILD/draw_imgui.o"
IMGUI_OBJS="$BUILD/imgui.o $BUILD/imgui_draw.o $BUILD/imgui_tables.o $BUILD/imgui_widgets.o"
step "link metal + SDL2"
clang++ $CORE $IMGUI_OBJS "$BUILD/overlay_metal.o" "$BUILD/imgui_impl_metal.o" -framework Metal -framework QuartzCore \
  -framework Foundation "$BUILD/overlay_sdl2.o" "$BUILD/link_stub.o" -L$SDL2_LIBDIR -lSDL2 -o "$BUILD/link_metal_sdl2"

# ---- the headless tests ----
TESTFLAGS="$WARN -I$HERE -DOVERLAY_PREFIX=\"TEST\""
step "build tests"
clang++ $TESTFLAGS "$HERE/tests/input_map_test.cpp" "$HERE/input/input_map.cpp" "$HERE/input/consoles.cpp" -o "$BUILD/input_map_test"
clang++ $TESTFLAGS "$HERE/tests/overlay_core_test.cpp" "$HERE/core/overlay_core.cpp" "$HERE/core/overlay_draw.cpp" \
  "$HERE/input/input_map.cpp" "$HERE/input/consoles.cpp" -o "$BUILD/overlay_core_test"
clang++ $TESTFLAGS "$HERE/tests/example_table_test.cpp" "$HERE/example_options.cpp" "$HERE/core/overlay_core.cpp" \
  "$HERE/core/overlay_draw.cpp" "$HERE/input/input_map.cpp" "$HERE/input/consoles.cpp" -o "$BUILD/example_table_test"
for t in input_map_test overlay_core_test example_table_test; do
  step "run $t"
  "$BUILD/$t"
done
step "all checks passed (build dir: $BUILD)"
