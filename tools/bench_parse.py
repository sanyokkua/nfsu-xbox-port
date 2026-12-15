#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
"""Benchmark log parser for tools/bench.sh.
  python3 -IB tools/bench_parse.py parse <run.log> [<frames.csv>]  |  median < rows  |  stamp < game-output > run.log

parse: reads a RECOMP_FPS_LOG=1 run log (and the RECOMP_FRAME_CSV file) and prints one tab-separated row, race part only:
    fps_mean  p50  p95  p99  max  stutters  hitches  worst_hitch_ms
Frame figures come from the host's "[perf] frames: N flips in S s (F fps), frame ms p50 .. p95 .. p99 .. max .., stutters K
(> L ms)" line, printed per 10 s window. Race part = from the first guest file open under \\TRACKS\\ (the "[PATH] ...\\TRACKS\\..."
line: a track is only opened when a race loads) to the end of the log. The first window after the marker holds the load and
is dropped.
  Exact (preferred): when the log lines carry a time stamp (see stamp) and the CSV is given, the race part is every flip
  after the end of that dropped window, and fps_mean, p50, p95, p99 (nearest rank, as the host does it), max and the stutter
  count (intervals over the window lines' limit) are computed from the intervals themselves.
  Fallback (no stamps, no CSV, or no flip left): from the windows: fps_mean = flips / seconds, p50 / p95 / p99 = flip-weighted
  median of the windows' values, max = largest window max, stutters = sum.
hitches = [hitch] lines after the marker (the game prints at most 30 per 10 s window; each is a flip over 50 ms),
worst_hitch_ms = the largest of them.
stamp: copies stdin to stdout with each line prefixed by "<us> ", the host's clock (CLOCK_UPTIME_RAW, microseconds), the
clock of the CSV's host_us. tools/bench.sh pipes the game's output through it; parse accepts stamped and plain logs.
median: reads such rows on stdin and prints the column-wise median (NA ignored).
"""
import math
import re
import sys
import time

MARKER = re.compile(r"\[PATH\] .*[\\/]TRACKS[\\/]", re.I)
STAMP = re.compile(r"^(\d+) (?=\[|\s|$)")
PERF = re.compile(r"^\[perf\] frames: (\d+) flips in ([\d.]+) s \(([\d.]+) fps\), frame ms p50 ([\d.]+) p95 ([\d.]+) "
                  r"p99 ([\d.]+) max ([\d.]+), stutters (\d+) \(> ([\d.]+) ms\)")
HITCH = re.compile(r"^\[hitch\] frame \d+: ([\d.]+) ms")
KEYS = ("fps_mean", "p50", "p95", "p99", "max", "stutters", "hitches", "worst_hitch_ms")
NCOL = len(KEYS)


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


def percentile(sorted_vals, q):
    """Nearest rank, as the host's hc_percentile."""
    n = len(sorted_vals)
    i = max(int(math.ceil(q * n)) - 1, 0)
    return sorted_vals[min(i, n - 1)]


def read_csv(text):
    """(host_us, interval_us) of every flip with an interval (the first flip, and one after a gap, has 0)."""
    rows = []
    for ln in text.splitlines()[1:]:
        f = ln.split(",")
        if len(f) == 3 and f[1].isdigit() and f[2].isdigit() and int(f[2]) > 0:
            rows.append((int(f[1]), int(f[2])))
    return rows


def parse_log(text, csv_text=None):
    race = False
    windows = []            # (flips, secs, fps, p50, p95, p99, max, stutters, limit_ms) after the marker
    load_end_us = None      # time stamp of the end of the first window after the marker (the dropped load window)
    hitches = []
    for line in text.splitlines():
        s = line.strip()
        m = STAMP.match(s)
        us = int(m.group(1)) if m else None
        if m:
            s = s[m.end():].strip()
        if not race:
            if MARKER.search(s):
                race = True
            continue
        m = PERF.match(s)
        if m:
            if not windows:
                load_end_us = us
            windows.append((int(m.group(1)), float(m.group(2)), float(m.group(3))) + tuple(float(x) for x in m.groups()[3:7])
                           + (int(m.group(8)), float(m.group(9))))
            continue
        m = HITCH.match(s)
        if m:
            hitches.append(float(m.group(1)))
    clean = [w for w in windows[1:] if w[0] > 0]
    r = {k: None for k in KEYS}
    r["hitches"] = len(hitches) if race else 0
    r["worst_hitch_ms"] = max(hitches) if hitches else None
    flips = []
    if csv_text and load_end_us is not None and clean:
        flips = sorted(iv for t, iv in read_csv(csv_text) if t > load_end_us)
    if flips:
        limit_us = clean[0][8] * 1000.0
        r["fps_mean"] = len(flips) / (sum(flips) / 1e6)
        r["p50"], r["p95"], r["p99"] = (percentile(flips, q) / 1000.0 for q in (0.50, 0.95, 0.99))
        r["max"] = flips[-1] / 1000.0
        r["stutters"] = sum(1 for iv in flips if iv > limit_us)
    elif clean:
        r["fps_mean"] = sum(w[0] for w in clean) / sum(w[0] / w[2] for w in clean if w[2] > 0)
        for key, idx in (("p50", 3), ("p95", 4), ("p99", 5)):
            r[key] = wmedian([(w[idx], w[0]) for w in clean])
        r["max"] = max(w[6] for w in clean)
        r["stutters"] = sum(w[7] for w in clean)
    return r


def fmt(v):
    return "NA" if v is None else "%g" % v


def fields(r):
    return [fmt(r[k]) for k in KEYS]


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


def stamp(src, dst):
    for raw in src:
        us = time.clock_gettime_ns(time.CLOCK_UPTIME_RAW) // 1000
        dst.write(b"%d " % us + raw)
        dst.flush()


def read_text(path):
    with open(path, errors="replace") as f:
        return f.read()


def main(argv):
    if len(argv) in (3, 4) and argv[1] == "parse":
        csv = None
        if len(argv) == 4:
            try:
                csv = read_text(argv[3])
            except OSError:
                csv = None
        print("\t".join(fields(parse_log(read_text(argv[2]), csv))))
        return 0
    if len(argv) == 2 and argv[1] == "median":
        rows = [ln.rstrip("\n").split("\t") for ln in sys.stdin if ln.strip()]
        rows = [r for r in rows if len(r) == NCOL]
        print("\t".join(median_row(rows) if rows else ["NA"] * NCOL))
        return 0
    if len(argv) == 2 and argv[1] == "stamp":
        stamp(sys.stdin.buffer, sys.stdout.buffer)
        return 0
    sys.stderr.write(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
