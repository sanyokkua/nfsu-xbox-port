#!/bin/bash
# tests/post/run.sh <plain dump .bmp>: build and run the offline harness (macOS, Metal).
set -euo pipefail
D="$(cd "$(dirname "$0")" && pwd)"; T="$(mktemp -d)"
clang -fobjc-arc -O1 -Wno-unguarded-availability-new -o "$T/post_harness" "$D/post_harness.m" \
  -framework Metal -framework Foundation -framework QuartzCore -lm
"$T/post_harness" "$1"; rm -rf "$T"
