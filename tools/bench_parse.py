#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
"""Benchmark log parser for tools/bench.sh.   python3 -IB tools/bench_parse.py parse <run.log>  |  median < rows

parse: reads a RECOMP_FPS_LOG=1 run log and prints one tab-separated row, race part only:
    fps_mean  p50  p95  p99  stutters  hitches  worst_hitch_ms
Race part = from the first guest file open under \\TRACKS\\ (the "[PATH] ...\\TRACKS\\..." line: a track is only opened
when a race loads) to the end of the log. The game prints [fps]/[ftime] once per 10 s window, so only window figures
exist: the first window after the marker holds the load and is dropped; fps_mean = frames / seconds over the rest;
p50 and p99 = frame-weighted median of the windows' flip p50 / p99 (ms). Columns the log cannot give are NA: p95 and
stutters (no per-frame data; [ftime] prints only p50, p99, max). hitches = [hitch] lines after the marker (the game
prints at most 30 per 10 s window; each is a flip over 50 ms), worst_hitch_ms = the largest of them.
median: reads such rows on stdin and prints the column-wise median (NA ignored).
"""
import re
import sys

MARKER = re.compile(r"\[PATH\] .*[\\/]TRACKS[\\/]", re.I)
FPS = re.compile(r"^\[fps\] ([\d.]+) fps \(frame (\d+)\)")
FTIME = re.compile(r"^\[ftime\] flip: (\d+) frames, p50 ([\d.]+) p99 ([\d.]+) max ([\d.]+) ms")
HITCH = re.compile(r"^\[hitch\] frame \d+: ([\d.]+) ms")
NCOL = 7


def wmedian(pairs):
    """Median of (value, weight) pairs: the smallest value whose cumulative weight reaches half."""
    pairs = sorted(pairs)
    half = sum(w for _, w in pairs) / 2.0
    acc = 0.0
    for v, w in pairs:
        acc += w
        if acc >= half:
            return v
    return None


def parse_log(text):
    race = False
    windows = []            # (fps, frames, p50, p99) after the marker
    pending = None
    hitches = []
    for line in text.splitlines():
        s = line.strip()
        if not race:
            if MARKER.search(s):
                race = True
            continue
        m = FPS.match(s)
        if m:
            pending = float(m.group(1))
            continue
        m = FTIME.match(s)
        if m and pending is not None:
            windows.append((pending, int(m.group(1)), float(m.group(2)), float(m.group(3))))
            pending = None
            continue
        m = HITCH.match(s)
        if m:
            hitches.append(float(m.group(1)))
    clean = [w for w in windows[1:] if w[0] > 0 and w[1] > 0]
    r = {"fps_mean": None, "p50": None, "p95": None, "p99": None, "stutters": None,
         "hitches": len(hitches) if race else 0, "worst_hitch_ms": max(hitches) if hitches else None}
    if clean:
        r["fps_mean"] = sum(w[1] for w in clean) / sum(w[1] / w[0] for w in clean)
        r["p50"] = wmedian([(w[2], w[1]) for w in clean])
        r["p99"] = wmedian([(w[3], w[1]) for w in clean])
    return r


def fmt(v):
    return "NA" if v is None else "%g" % v


def fields(r):
    return [fmt(r[k]) for k in ("fps_mean", "p50", "p95", "p99", "stutters", "hitches", "worst_hitch_ms")]


def median_row(rows):
    out = []
    for c in range(NCOL):
        vals = sorted(float(r[c]) for r in rows if r[c] != "NA")
        if not vals:
            out.append("NA")
            continue
        n = len(vals)
        out.append(fmt(vals[n // 2] if n % 2 else (vals[n // 2 - 1] + vals[n // 2]) / 2.0))
    return out


def main(argv):
    if len(argv) == 3 and argv[1] == "parse":
        with open(argv[2], errors="replace") as f:
            print("\t".join(fields(parse_log(f.read()))))
        return 0
    if len(argv) == 2 and argv[1] == "median":
        rows = [ln.rstrip("\n").split("\t") for ln in sys.stdin if ln.strip()]
        rows = [r for r in rows if len(r) == NCOL]
        print("\t".join(median_row(rows) if rows else ["NA"] * NCOL))
        return 0
    sys.stderr.write(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
