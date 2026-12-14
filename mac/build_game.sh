#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
# Makes the game's program on the player's Mac from their own default.xbe, with Apple's Command Line Tools only.
#
#   build_game.sh translate <kit> <default.xbe> <work>
#   build_game.sh compile   <kit> <libs dir> <work> <out binary>
#
# <kit> is the folder made by tools/kit.py (lift/, py/, lib/). <libs dir> holds the SDL dylibs.
# translate: the lifter turns the program into C files in <work>/gen. A finished run leaves <work>/gen/.done.
# compile:   clang builds every C file into <work>/obj, then the runtime objects are linked in; the result is <out>.
#            NFSU1_BUILD_JOBS sets the number of parallel compiles (default: the performance cores).
# stdout:    "PROGRESS <0-100> <text>" lines for the current phase, "ERROR <plain message>" on failure.
# Exit:      0 done, 1 failed (an ERROR line was printed), 2 wrong usage.
set -uo pipefail

say()  { echo "PROGRESS $1 $2"; }
die()  { echo "ERROR $1"; exit 1; }
absolute() { (cd "$(dirname "$1")" && echo "$(pwd -P)/$(basename "$1")"); }   # the lifter changes directory

find_tools() {
  CC="$(xcrun -f clang 2>/dev/null)" && CXX="$(xcrun -f clang++ 2>/dev/null)" ||
    die "The Command Line Tools have no C compiler. Open Terminal, type: xcode-select --install"
  SDK="$(xcrun --show-sdk-path 2>/dev/null)"
  [ -d "$SDK" ] || die "The Command Line Tools have no macOS SDK. Open Terminal, type: xcode-select --install"
}

translate() {
  local kit="$1" xbe="$2" work="$3"
  [ -f "$xbe" ] || die "The game's program (default.xbe) is missing."
  mkdir -p "$work"
  work="$(absolute "$work")"; kit="$(absolute "$kit")"; xbe="$(absolute "$xbe")"
  if [ ! -f "$work/gen/.done" ]; then
    say 5 "Translating the game's program to C"
    rm -rf "$work/gen" "$work/tk"
    mkdir -p "$work/gen" "$work/tk"
    cp -R "$kit/lift/tools" "$kit/lift/templates" "$work/tk/"
    env PATH=/usr/bin:/bin PYTHONPATH="$kit/py" PYTHONDONTWRITEBYTECODE=1 XBOXRECOMP_DIR="$work/tk" \
        NFSU1_XBE="$xbe" NFSU1_GEN_DIR="$work/gen" \
        nice -n 10 bash "$kit/lift/com/tools/regen.sh" >"$work/lift.log" 2>&1 ||
      die "The game's program could not be translated. Details: $(tail -n 2 "$work/lift.log" | tr '\n' ' ')"
    touch "$work/gen/.done"
  fi
  say 100 "Translated"
}

compile_one() {   # run once per source by compile(); CC, WORK are exported
  local src="$1" obj
  obj="$WORK/obj/$(basename "${src%.c}").o"
  [ -f "$obj" ] && [ "$obj" -nt "$src" ] && return 0
  nice -n 10 "$CC" @"$WORK/flags.rsp" -c "$src" -o "$obj.tmp" 2>>"$WORK/compile.log" && mv "$obj.tmp" "$obj"
}

objects_done() { find "$WORK/obj" -name '*.o' | wc -l | tr -d ' '; }

compile() {
  local kit libs work out
  kit="$(absolute "$1")"; libs="$(absolute "$2")"; WORK="$(absolute "$3")"; out="$(absolute "$4")"
  work="$WORK"
  find_tools
  local sources=("$work"/gen/*.c) total=${#sources[@]}
  [ "$total" -gt 1 ] || die "There is no translated game code to compile."
  local jobs="${NFSU1_BUILD_JOBS:-}"
  [ -n "$jobs" ] || jobs="$(/usr/sbin/sysctl -n hw.perflevel0.physicalcpu 2>/dev/null || /usr/sbin/sysctl -n hw.ncpu)"

  mkdir -p "$work/obj"
  { printf '"%s"\n' -isysroot "$SDK" -I "$work/gen"; sed 's/.*/"&"/' "$kit/lib/cflags.txt"; } >"$work/flags.rsp"
  export CC WORK
  export -f compile_one
  printf '%s\0' "${sources[@]}" | xargs -0 -n 1 -P "$jobs" bash -c 'compile_one "$1"' _ &
  local pid=$!
  while kill -0 "$pid" 2>/dev/null; do
    local n; n="$(objects_done)"
    say $((95 * n / total)) "Compiling the game: $n of $total files"
    sleep 2
  done
  wait "$pid"
  [ "$(objects_done)" -eq "$total" ] ||
    die "The game code could not be compiled. Details: $(grep -m2 error "$work/compile.log" | tr '\n' ' ')"

  say 96 "Linking the game"
  local args=() line
  while IFS= read -r line; do
    line="${line//@KIT@/$kit}"
    args+=("${line//@FW@/$libs}")
  done <"$kit/lib/link.txt"
  mkdir -p "$(dirname "$out")"
  "$CXX" -isysroot "$SDK" -arch arm64 -mmacosx-version-min=15.0 -Wl,-headerpad_max_install_names \
      -Wl,-rpath,@executable_path/../Frameworks -o "$out.tmp" "$work"/obj/*.o "${args[@]}" >"$work/link.log" 2>&1 ||
    die "The game could not be linked. Details: $(grep -m2 -i error "$work/link.log" | tr '\n' ' ')"
  mv "$out.tmp" "$out"
  say 100 "Linked"
}

# when sourced (by the tests), only the functions are defined
[ "${BASH_SOURCE[0]}" = "$0" ] || return 0
case "${1:-}" in
  translate) [ $# -eq 4 ] || { echo "usage: $0 translate <kit> <default.xbe> <work>" >&2; exit 2; }
             translate "$2" "$3" "$4" ;;
  compile)   [ $# -eq 5 ] || { echo "usage: $0 compile <kit> <libs dir> <work> <out binary>" >&2; exit 2; }
             compile "$2" "$3" "$4" "$5" ;;
  *)         echo "usage: $0 translate|compile ..." >&2; exit 2 ;;
esac
