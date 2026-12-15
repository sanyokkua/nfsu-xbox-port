#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
# Benchmark harness: scripted Quick Race (throttle held) in a throwaway HOME on a fresh APFS clone of the disc, 1 discarded
# warm-up + 3 timed runs, one TSV row per run plus a median row, appended to $BENCH_OUT.
#   tools/bench.sh <binary> <stage> <label>
# Stages: see the table in stage_def below (the only place that lists them). The frame rate is the step lock's: 30 fps by
# default, 60 with the tweak (NFSU2_FPS60=1): stage raw60, or BENCH_LOCK=60 for any other stage.
# Quiet check: refuses to start unless the CPU is at least 75 % idle over 3 s (top) and no other *_recomp process runs.
# (Not the load average: on macOS it counts idle background threads and stays near 3-4 on an idle Mac.)
# (BENCH_FORCE=1 skips it, for dry runs only; the rows are marked "forced" and are NOT valid measurements).
# Env: BENCH_GAME   extracted disc folder (default: what scratch/nfsu-migrate/bin/route.sh clones)
#      BENCH_CACHE  persistent per-binary working dirs (shader caches stay warm there)
#      BENCH_OUT    results TSV      BENCH_RUNS (3)  BENCH_WARMUP (1)  BENCH_SECS (82)  BENCH_LOCK (30 or 60)
# Columns: date, git sha (of this repo), binary sha1, stage, label, run, load avg (1 min, just before the run; the
# median row has the largest), power, thermal, fps mean, frame ms p50 / p95 / p99 / max, stutters, hitch count, worst
# hitch ms, note. Frame figures: the host's RECOMP_FRAME_CSV (every flip, exact percentiles) mapped to the race part by the
# time stamps of the log (the game's output goes through "bench_parse.py stamp"), with the host's 10 s "[perf] frames:"
# lines as the fallback, through tools/bench_parse.py, race part only; what neither gives is NA (see bench_parse.py).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# The workspace folder (holds the port repo, scratch/): two levels above this repo's .git, also from a worktree.
REPO="$(cd "$(git -C "$ROOT" rev-parse --git-common-dir)/.." && pwd)"; W="$(dirname "$REPO")"
[ $# -eq 3 ] || { echo "usage: tools/bench.sh <binary> <stage> <label>" >&2; exit 2; }
BIN="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"; STAGE="$2"; LABEL="$3"
[ -x "$BIN" ] || { echo "bench: $BIN is not an executable" >&2; exit 2; }
GAME="${BENCH_GAME:-$REPO/game/extracted}"
[ -d "$GAME" ] || { echo "bench: no game folder $GAME (set BENCH_GAME)" >&2; exit 2; }
ROUTE="${BENCH_ROUTE:-$W/scratch/nfsu-migrate/route.txt}"
OUT="${BENCH_OUT:-$W/scratch/nfsu-migrate/bench/results.tsv}"
RUNS="${BENCH_RUNS:-3}"; WARMUP="${BENCH_WARMUP:-1}"; SECS="${BENCH_SECS:-82}"
BSHA="$(shasum -a 1 "$BIN" | cut -c1-10)"
CACHE="${BENCH_CACHE:-$W/scratch/nfsu-migrate/bench-cache}/$BSHA"
GSHA="$(git -C "$ROOT" rev-parse --short HEAD)$(git -C "$ROOT" diff --quiet HEAD -- 2>/dev/null || echo -dirty)"
# Throttle: held from RT_FROM ms to RT_FROM+RT_MS ms after the first pad read (the race starts at about 40-45 s). No
# closing START (pause): it would land in the last 10 s [fps] window; the smoke timer ends the run.
RT_FROM=46000; RT_MS=28000

# ---- the stage table (the only place) ---------------------------------------------------------------------------
# Sets WIN (window WxH, 1280 wide), OPTS (nfsu1x_options.txt lines) and SENV (extra env, later wins over RAW_ENV).
RAW_ENV="RECOMP_GL_SCALE=1 RECOMP_WIDESCREEN=0 RECOMP_FE_YAW=0 NFSU2_BLOOM=0 NFSU2_AO=0 NFSU2_GAMMA=original RECOMP_VK_FXAA=0 NFSU2_SCREEN=fit"
RAW_OPTS="reflections=1 scale=100 fxaa=0 aniso=1 square=0"
stage_def() {
  WIN=1280x960; OPTS="$RAW_OPTS"; SENV=""
  case "$1" in
    raw30)      ;;                                                                      # 4:3, the default step lock (30)
    raw60)      SENV="NFSU2_FPS60=1" ;;                                                 # 4:3, the 60 fps tweak
    aspect169)  WIN=1280x720;  SENV="RECOMP_WIDESCREEN=1" ;;                           # 16:9 (Hor+ default)
    aspect1610) WIN=1280x800;  SENV="RECOMP_WIDESCREEN=1 NFSU2_SCREEN=fit" ;;           # 16:10, bars
    fill1610)   WIN=1280x800;  SENV="RECOMP_WIDESCREEN=1 NFSU2_SCREEN=screen" ;;        # 16:10 picture, no bars
    scale1)     ;;                                                                      # the base, named for the ladder
    scale2|scale3|scale4)                                                               # no scale= in the file: env rules
                OPTS="reflections=1 fxaa=0 aniso=1 square=0"; SENV="RECOMP_GL_SCALE=${1#scale}" ;;
    fx_bloom)   SENV="NFSU2_BLOOM=0.35" ;;
    fx_ao)      SENV="NFSU2_AO=1" ;;
    fx_fxaa)    OPTS="reflections=1 scale=100 fxaa=1 aniso=1 square=0"; SENV="RECOMP_VK_FXAA=1" ;;
    fx_aniso16) OPTS="reflections=1 scale=100 fxaa=0 aniso=16 square=0" ;;
    fx_square)  OPTS="reflections=1 scale=100 fxaa=0 aniso=1 square=1" ;;
    fx_horplus) WIN=1280x720;  SENV="RECOMP_WIDESCREEN=1 RECOMP_HORPLUS=1" ;;
    *) echo "bench: unknown stage '$1' (raw30 raw60 aspect169 aspect1610 fill1610 scale1 scale2 scale3 scale4" \
            "fx_bloom fx_ao fx_fxaa fx_aniso16 fx_square fx_horplus)" >&2; exit 2 ;;
  esac
}
COMMON_ENV="RECOMP_FPS_LOG=1 RECOMP_DRAW_STATS=1 NFSU2_FULLSCREEN=0 NFSU2_FPS_COUNTER=0"
stage_def "$STAGE"
case "${BENCH_LOCK:-30}" in 30) ;; 60) [ "$STAGE" = raw30 ] || SENV="NFSU2_FPS60=1 $SENV" ;;
  *) echo "bench: BENCH_LOCK must be 30 or 60" >&2; exit 2 ;; esac
# -----------------------------------------------------------------------------------------------------------------

load1() { sysctl -n vm.loadavg | awk '{print $2}'; }
idle3() { top -l 2 -n 0 -s 3 | awk '/CPU usage/ {v=$7} END {sub("%","",v); print v+0}'; }
others() { ps -axo comm= | awk -F/ '$NF ~ /_recomp$/ {print $NF}' | sort -u | tr '\n' ' '; }
power() { pmset -g batt | head -1 | sed -n "s/.*'\(.*\)'.*/\1/p"; }
thermal() {
  local t; t="$(pmset -g therm | grep -E 'CPU_Speed_Limit|Scheduler_Limit' | tr -s ' \t' ' ' | tr '\n' ';')"
  echo "${t:-nominal}"
}
NOTE=""
LOAD0="$(load1)"; OTHERS="$(others)"
if [ "${BENCH_FORCE:-0}" = 1 ]; then
  NOTE="forced"
  echo "bench: BENCH_FORCE=1, quiet check skipped (load $LOAD0, other: ${OTHERS:-none}); rows are marked 'forced', not a valid measurement" >&2
else
  IDLE0="$(idle3)"
  if ! awk -v i="$IDLE0" 'BEGIN{exit !(i >= 75)}'; then
    echo "bench: refusing to start: the CPU is $IDLE0 % idle (must be at least 75). Wait for the machine to go quiet." >&2; exit 3
  fi
  if [ -n "$OTHERS" ]; then
    echo "bench: refusing to start: another *_recomp process is running: $OTHERS" >&2; exit 3
  fi
fi

# Pad script: the route's steps, minus its closing START, plus the throttle step.
STEPS="$(sed 's/,\{0,1\}[0-9]*:start:150$//' "$ROUTE")"
SCRIPT="${STEPS},${RT_FROM}:rt:${RT_MS}"

mkdir -p "$CACHE" "$(dirname "$OUT")"
[ -s "$OUT" ] || printf 'date\tgit\tbinary\tstage\tlabel\trun\tload\tpower\tthermal\tfps_mean\tms_p50\tms_p95\tms_p99\tms_max\tstutters\thitches\tworst_hitch_ms\tnote\n' > "$OUT"
TMP="$(mktemp -d "$(dirname "$CACHE")/run.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

# run_once <n>: one game run; prints the 8 parsed columns on stdout. The clone is deleted afterwards.
run_once() {
  local n="$1" h="$TMP/home" g="$TMP/game" log="$TMP/run$1.log" csv="$TMP/run$1.csv" v
  local unset_args=()
  for v in $(env | sed -n 's/^\(\(NFSU2\|RECOMP\)_[A-Za-z0-9_]*\)=.*/\1/p'); do unset_args+=(-u "$v"); done
  rm -rf "$h" "$g"; mkdir -p "$h"; cp -c -R "$GAME" "$g"
  printf '%s\n' $OPTS > "$CACHE/nfsu1x_options.txt"
  # shellcheck disable=SC2086
  ( cd "$CACHE" && env ${unset_args[@]+"${unset_args[@]}"} HOME="$h" NFSU2_GAME_DIR="$g" NFSU2_SMOKE_SECONDS="$SECS" \
      RECOMP_PAD_SCRIPT="$SCRIPT" NFSU2_WINDOW="$WIN" RECOMP_FRAME_CSV="$csv" $COMMON_ENV $RAW_ENV $SENV "$BIN" 2>&1 \
      | python3 -IB "$ROOT/tools/bench_parse.py" stamp > "$log" ) || true
  rm -rf "$g" "$h"
  grep -aq "smoke time limit reached" "$log" || echo "bench: run $n did not exit by the smoke timer" >&2
  python3 -IB "$ROOT/tools/bench_parse.py" parse "$log" "$csv"
  [ -n "${BENCH_KEEP_LOG:-}" ] && cp "$log" "$BENCH_KEEP_LOG.$n" && { [ ! -f "$csv" ] || cp "$csv" "$BENCH_KEEP_LOG.$n.csv"; } || true
  rm -f "$log" "$csv"
}

DATE="$(date +%Y-%m-%dT%H:%M:%S)"
POW="$(power)"; THERM="$(thermal)"
for ((i = 1; i <= WARMUP; i++)); do echo "bench: warm-up $i (discarded)" >&2; run_once 0 > /dev/null; done
ROWS=""; MAXLOAD=0
for ((i = 1; i <= RUNS; i++)); do
  L="$(load1)"; MAXLOAD="$(awk -v a="$MAXLOAD" -v b="$L" 'BEGIN{print (b > a ? b : a)}')"
  echo "bench: run $i/$RUNS $STAGE (load $L)" >&2
  P="$(run_once "$i")"
  ROWS="${ROWS}${P}"$'\n'
  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$DATE" "$GSHA" "$BSHA" "$STAGE" "$LABEL" "$i" "$L" "$POW" "$THERM" "$P" "$NOTE" >> "$OUT"
  tail -1 "$OUT"
done
M="$(printf '%s' "$ROWS" | python3 -IB "$ROOT/tools/bench_parse.py" median)"
printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$DATE" "$GSHA" "$BSHA" "$STAGE" "$LABEL" median "$MAXLOAD" "$POW" "$THERM" "$M" "$NOTE" >> "$OUT"
tail -1 "$OUT"
