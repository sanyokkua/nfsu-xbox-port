# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
"""Unit tests for tools/bench_parse.py on synthetic logs (no game data).  python3 -IB tests/test_bench_parse.py"""
import os
import subprocess
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.join(os.path.dirname(HERE), "tools")
sys.path.insert(0, TOOLS)
import bench_parse as P  # noqa: E402

MARK = r"  [PATH] \Device\CdRom0\TRACKS\TEX1003TRACK.BIN"


def win(n, secs, p50, p95, p99, mx, st, lim=33.4):
    return ("[perf] CPU 120%% of a core: emu 80%% p47; thermal nominal, 40 threads\n"
            "[perf] frames: %d flips in %.1f s (%.1f fps), frame ms p50 %.2f p95 %.2f p99 %.2f max %.2f, stutters %d (> %.1f ms)\n"
            % (n, secs, n / secs, p50, p95, p99, mx, st, lim))


FE = win(300, 10.0, 33.3, 34.0, 40.0, 90.0, 1)       # front end: must not count
LOAD = win(250, 10.0, 16.7, 30.0, 300.0, 900.0, 5)   # first window after the marker: holds the load, dropped
W1 = win(600, 10.0, 16.69, 16.99, 17.20, 79.69, 2)
W2 = win(580, 10.0, 16.80, 20.00, 22.00, 30.00, 1)
HITCH = "[hitch] frame 2683: 152 ms -- 11 programs compiled (87 ms), 273 textures 13.9 MB (49 ms), 1786 draws, 22 pipelines (1 ms)\n"
HITCH_FE = "[hitch] frame 2: 1041 ms -- 2 programs compiled (1 ms), 0 textures\n"
HITCH2 = "[hitch] frame 3000: 80 ms -- 0 programs compiled (0 ms), 0 textures\n"


def log(*parts):
    return "".join(parts)


def stamped(parts):
    """parts: (time in us, text) pairs -> a stamped log."""
    return "".join("%d %s\n" % (t, ln) for t, x in parts for ln in x.splitlines())


def csv(rows):
    return "flip,host_us,interval_us\n" + "".join("%d,%d,%d\n" % (i, t, iv) for i, (t, iv) in enumerate(rows))


class Windows(unittest.TestCase):
    def test_race_part_only(self):
        r = P.parse_log(log(HITCH_FE, FE, MARK + "\n", HITCH, LOAD, W1, HITCH2, W2))
        self.assertEqual(r["hitches"], 2)               # the front-end hitch is before the marker
        self.assertEqual(r["worst_hitch_ms"], 152.0)
        self.assertAlmostEqual(r["fps_mean"], 1180 / 20.0, places=6)
        self.assertEqual(r["p50"], 16.69)               # flip-weighted median of 16.69 (600) and 16.80 (580)
        self.assertEqual(r["p95"], 16.99)
        self.assertEqual(r["p99"], 17.20)
        self.assertEqual(r["max"], 79.69)
        self.assertEqual(r["stutters"], 3)

    def test_no_marker_gives_na(self):
        r = P.parse_log(log(FE, HITCH_FE))
        self.assertIsNone(r["fps_mean"])
        self.assertIsNone(r["stutters"])
        self.assertEqual(r["hitches"], 0)
        self.assertIsNone(r["worst_hitch_ms"])

    def test_marker_but_no_clean_window(self):
        r = P.parse_log(log(MARK + "\n", LOAD))
        self.assertIsNone(r["fps_mean"])
        self.assertIsNone(r["p95"])

    def test_ignores_garbage_and_other_perf_lines(self):
        r = P.parse_log(log(MARK + "\n", LOAD, "[perf] APU pacing: ok\n", "garbage\n", W1))
        self.assertAlmostEqual(r["fps_mean"], 60.0)
        self.assertEqual(r["p99"], 17.20)

    def test_stamped_log_without_csv_uses_windows(self):
        r = P.parse_log(stamped([(1000, FE), (2000, MARK + "\n"), (3000, LOAD), (4000, W1)]))
        self.assertEqual(r["p95"], 16.99)
        self.assertEqual(r["stutters"], 2)

    def test_format_row(self):
        r = P.parse_log(log(MARK + "\n", HITCH, LOAD, W1))
        self.assertEqual(P.fields(r), ["60", "16.69", "16.99", "17.2", "79.69", "2", "1", "152"])


class Exact(unittest.TestCase):
    # The load window ends at 20 s (stamp of its [perf] line); the CSV has 10 slow flips before that and 100 flips after.
    def setUp(self):
        pre = [(19_000_000 + i * 1000, 500_000) for i in range(10)]              # load: huge intervals, dropped
        post = [(20_000_100 + i * 100_000, 16_000 + i * 100) for i in range(100)]  # 16.0 .. 25.9 ms
        post[40] = (post[40][0], 90_000)                                          # two stutters (> 33.4 ms)
        post[70] = (post[70][0], 40_000)
        self.rows = [(18_000_000, 0)] + pre + post
        self.text = stamped([(5_000_000, MARK + "\n"), (20_000_000, LOAD), (30_000_000, W1)])

    def test_exact_percentiles_from_csv(self):
        r = P.parse_log(self.text, csv(self.rows))
        ivs = sorted(iv for _, iv in self.rows[11:])
        self.assertAlmostEqual(r["fps_mean"], 100 / (sum(ivs) / 1e6), places=6)
        self.assertEqual(r["p50"], ivs[49] / 1000.0)
        self.assertEqual(r["p95"], ivs[94] / 1000.0)
        self.assertEqual(r["p99"], ivs[98] / 1000.0)
        self.assertEqual(r["max"], 90.0)
        self.assertEqual(r["stutters"], 2)

    def test_flip_stamped_exactly_at_load_end_is_not_race(self):
        rows = [(20_000_000, 999_000)] + [(20_000_001 + i, 16_000) for i in range(10)]
        r = P.parse_log(self.text, csv(rows))
        self.assertEqual(r["max"], 16.0)

    def test_csv_without_race_flips_falls_back_to_windows(self):
        r = P.parse_log(self.text, csv([(1_000_000, 16_000)]))
        self.assertEqual(r["p99"], 17.20)

    def test_unstamped_log_ignores_csv(self):
        r = P.parse_log(log(MARK + "\n", LOAD, W1), csv(self.rows))
        self.assertEqual(r["p99"], 17.20)

    def test_nearest_rank(self):
        self.assertEqual(P.percentile([1, 2, 3, 4], 0.50), 2)
        self.assertEqual(P.percentile([1, 2, 3, 4], 0.95), 4)
        self.assertEqual(P.percentile([5], 0.01), 5)

    def test_csv_skips_zero_intervals_and_junk(self):
        self.assertEqual(P.read_csv("flip,host_us,interval_us\n0,100,0\n1,200,100\nx\n2,300,100\n"), [(200, 100), (300, 100)])


class Median(unittest.TestCase):
    def test_median_per_column_with_na(self):
        rows = [["60", "16.7", "NA", "18", "90", "NA", "1", "152"],
                ["58.0", "16.9", "NA", "30.0", "80", "NA", "3", "NA"],
                ["59.0", "16.8", "NA", "20.0", "70", "NA", "2", "90"]]
        self.assertEqual(P.median_row(rows), ["59", "16.8", "NA", "20", "80", "NA", "2", "121"])

    def test_all_na(self):
        self.assertEqual(P.median_row([["NA"] * 8]), ["NA"] * 8)


class Cli(unittest.TestCase):
    def run_tool(self, *args, **kw):
        return subprocess.run([sys.executable, "-IB", os.path.join(TOOLS, "bench_parse.py")] + list(args),
                              capture_output=True, text=True, check=True, **kw).stdout

    def test_cli_parse_with_csv_and_median(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            p, c = os.path.join(d, "run.log"), os.path.join(d, "run.csv")
            with open(p, "w") as f:
                f.write(stamped([(1, MARK + "\n"), (2000, LOAD), (3000, W1)]))
            with open(c, "w") as f:
                f.write(csv([(2500 + i * 16_000, 16_000) for i in range(50)]))
            row = self.run_tool("parse", p, c).rstrip("\n").split("\t")
            self.assertEqual(row, ["62.5", "16", "16", "16", "16", "0", "0", "NA"])
            row = self.run_tool("parse", p, os.path.join(d, "missing.csv")).rstrip("\n").split("\t")   # no CSV: windows
            self.assertEqual(row, ["60", "16.69", "16.99", "17.2", "79.69", "2", "0", "NA"])
            out = self.run_tool("median", input="\t".join(row) + "\n" + "\t".join(row) + "\n")
            self.assertEqual(out.rstrip("\n").split("\t"), row)

    def test_stamp_prefixes_each_line(self):
        out = subprocess.run([sys.executable, "-IB", os.path.join(TOOLS, "bench_parse.py"), "stamp"],
                             input=b"[a] x\nlast", capture_output=True, check=True).stdout.decode().splitlines()
        self.assertEqual(len(out), 2)
        self.assertTrue(all(ln.split(" ", 1)[0].isdigit() for ln in out))
        self.assertTrue(out[0].endswith(" [a] x") and out[1].endswith(" last"))
        self.assertLessEqual(int(out[0].split(" ")[0]), int(out[1].split(" ")[0]))


if __name__ == "__main__":
    unittest.main()
