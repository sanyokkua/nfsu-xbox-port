#!/bin/bash
# The release build (build/release): lift the disc in game/extracted (once), then the Metal build against build/deps for
# macOS 15+. Its objects (minus the lifted chunks) go into the installer's kit (tools/kit.py, tools/make_dmg.sh).
# Needs: tools/build_deps.sh, .venv with capstone<6 (python3 -m venv .venv && .venv/bin/pip install 'capstone<6').
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; cd "$ROOT"
export PATH="$ROOT/.venv/bin:/opt/homebrew/bin:$PATH"
# Lift again when there is no lift yet, or when the lift's register model (its copies of recomp_types.h and recomp_cpu.h)
# is not the engine's: generated code from another register model does not link against this runtime.
TPL=engine/xboxrecomp/templates/runtime
# The translator writes the headers before the C files and recomp_dispatch.c last: a dispatch file older than the
# register header is a lift that stopped half way.
if [[ ! -f engine/gen/recomp_dispatch.c ]] || ! cmp -s engine/gen/recomp_types.h "$TPL/recomp_types.h" ||
   ! cmp -s engine/gen/recomp_cpu.h "$TPL/recomp_cpu.h" || [[ engine/gen/recomp_cpu.h -nt engine/gen/recomp_dispatch.c ]]; then
  NFSU1_XBE="$ROOT/game/extracted/default.xbe" NFSU1_GEN_DIR="$ROOT/engine/gen" engine/tools/regen.sh
fi
mkdir -p build; python3 tools/stubcheck.py > build/stubcheck.log || { grep -E " (BOUNDARY|code) " build/stubcheck.log; tail -1 build/stubcheck.log; exit 1; }
cmake -S engine -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DNFSU2_GEN_DIR="$ROOT/engine/gen" \
  -DNFSU2_METAL=ON -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
  -DCMAKE_PREFIX_PATH="$ROOT/build/deps" "-DCMAKE_IGNORE_PREFIX_PATH=/opt/homebrew;/usr/local" >/dev/null
cmake --build build/release
echo "release: build/release/nfsu2_recomp"
