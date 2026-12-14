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


def win(fps, frame, n, p50, p99, mx):
    return ("[fps] %.1f fps (frame %d), vblank 60.0\n"
            "[ftime] flip: %d frames, p50 %.1f p99 %.1f max %.1f ms, missed vsync 0; gpu: p50 1.0 p99 2.0 max 3.0 ms,"
            " over 16.7 ms 0; ready: p99 17.0 max 20.0 ms, missed vsync 0\n" % (fps, frame, n, p50, p99, mx))


FE = win(30.0, 300, 300, 33.3, 40.0, 90.0)          # front end: must not count
LOAD = win(50.0, 800, 500, 16.7, 30.0, 300.0)       # first window after the marker: holds the load, dropped
W1 = win(60.0, 1400, 600, 16.7, 18.0, 25.0)
W2 = win(58.0, 1980, 580, 16.8, 22.0, 70.0)
HITCH = "[hitch] frame 2683: 152 ms -- 11 programs compiled (87 ms), 273 textures 13.9 MB (49 ms), 1786 draws, 22 pipelines (1 ms)\n"
HITCH_FE = "[hitch] frame 2: 1041 ms -- 2 programs compiled (1 ms), 0 textures\n"
HITCH2 = "[hitch] frame 3000: 80 ms -- 0 programs compiled (0 ms), 0 textures\n"


def log(*parts):
    return "".join(parts)


class Parse(unittest.TestCase):
    def test_race_part_only(self):
        r = P.parse_log(log("[fps] cap: 60 (NFSU2_FPS_CAP=30 for 30)\n", HITCH_FE, FE, MARK + "\n", HITCH, LOAD, W1, HITCH2, W2))
        self.assertEqual(r["hitches"], 2)               # the front-end hitch is before the marker
        self.assertEqual(r["worst_hitch_ms"], 152.0)
        # windows W1 + W2: 1180 frames over 600/60 + 580/58 = 20 s
        self.assertAlmostEqual(r["fps_mean"], 1180 / 20.0, places=6)
        self.assertEqual(r["p50"], 16.7)                # weighted median of 16.7 (600) and 16.8 (580)
        self.assertEqual(r["p99"], 18.0)
        self.assertIsNone(r["p95"])
        self.assertIsNone(r["stutters"])

    def test_no_marker_gives_na(self):
        r = P.parse_log(log(FE, HITCH_FE))
        self.assertIsNone(r["fps_mean"])
        self.assertEqual(r["hitches"], 0)
        self.assertIsNone(r["worst_hitch_ms"])

    def test_marker_but_no_clean_window(self):
        r = P.parse_log(log(MARK + "\n", LOAD))
        self.assertIsNone(r["fps_mean"])
        self.assertIsNone(r["p50"])

    def test_ignores_garbage_and_cap_line(self):
        r = P.parse_log(log(MARK + "\n", LOAD, "[fps] counter on\n", "garbage\n", W1))
        self.assertAlmostEqual(r["fps_mean"], 60.0)

    def test_format_row(self):
        r = P.parse_log(log(MARK + "\n", HITCH, LOAD, W1))
        self.assertEqual(P.fields(r), ["60", "16.7", "NA", "18", "NA", "1", "152"])


class Median(unittest.TestCase):
    def test_median_per_column_with_na(self):
        rows = [["60", "16.7", "NA", "18", "NA", "1", "152"],
                ["58.0", "16.9", "NA", "30.0", "NA", "3", "NA"],
                ["59.0", "16.8", "NA", "20.0", "NA", "2", "90"]]
        self.assertEqual(P.median_row(rows), ["59", "16.8", "NA", "20", "NA", "2", "121"])

    def test_all_na(self):
        self.assertEqual(P.median_row([["NA"] * 7]), ["NA"] * 7)


class Cli(unittest.TestCase):
    def test_cli_parse_and_median(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "run.log")
            with open(p, "w") as f:
                f.write(log(MARK + "\n", LOAD, W1))
            out = subprocess.run([sys.executable, "-IB", os.path.join(TOOLS, "bench_parse.py"), "parse", p],
                                 capture_output=True, text=True, check=True).stdout
            self.assertEqual(out.rstrip("\n").split("\t"), ["60", "16.7", "NA", "18", "NA", "0", "NA"])
            out = subprocess.run([sys.executable, "-IB", os.path.join(TOOLS, "bench_parse.py"), "median"],
                                 input=out + out, capture_output=True, text=True, check=True).stdout
            self.assertEqual(out.rstrip("\n").split("\t"), ["60", "16.7", "NA", "18", "NA", "0", "NA"])


if __name__ == "__main__":
    unittest.main()
