# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
"""Tests of the progress reporting in mac/build_game.sh: a long phase must print PROGRESS lines that advance and LOG
lines while its tool runs. The script only defines functions when it is sourced.
Run: /usr/bin/python3 -IB -m unittest discover -s tests -p 'test_*.py'
"""
import os
import subprocess
import tempfile
import unittest

SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "mac", "build_game.sh")


def bash(code):
    r = subprocess.run(["/bin/bash", "-c", 'source "$1"; ' + code, "_", SCRIPT], capture_output=True, text=True)
    return r.returncode, r.stdout.splitlines()


class LiftProgress(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.log = os.path.join(self._tmp.name, "lift.log")

    def share(self, mode, text):
        with open(self.log, "w") as f:
            f.write(text)
        code, out = bash(f'LIFT_LOG="{self.log}"; lift_share {mode}')
        self.assertEqual(code, 0)
        return int(out[0])

    def test_recomp_share_follows_the_function_counter(self):
        self.assertEqual(self.share("recomp", "Loading data files...\n"), 0)
        self.assertEqual(self.share("recomp", "  [1/8000] Translating a...\n  [4001/8000] Translating b...\n"), 49)
        self.assertEqual(self.share("recomp", "  [8000/8000] Translating z...\n"), 99)
        self.assertEqual(self.share("recomp", "  [8000/8000] x\n\n=== Split Translation Complete (50.0s) ===\n"), 100)

    def test_disasm_share_follows_the_phase_number(self):
        self.assertEqual(self.share("disasm", "Phase 1: Loading binary image...\n"), 0)
        self.assertEqual(self.share("disasm", "Phase 4: Building cross-references...\n  .text... 40%\r  .text... 80%"), 42)
        self.assertEqual(self.share("disasm", "Phase 7: Writing output\n"), 85)

    def test_a_running_tool_reports_progress_and_log_lines_that_advance(self):
        fake = ('fake() { echo "Loading"; sleep 2.5; echo "  [1/100] Translating a"; sleep 2.5;'
                ' echo "  [60/100] Translating b"; sleep 2.5; echo done; }')
        code, out = bash(f'LIFT_LOG="{self.log}"; : >"$LIFT_LOG"; {fake}; phase "Translating the functions" recomp 30 99 fake; echo "rc=$?"')
        self.assertEqual(out[-1], "rc=0")
        progress = [l for l in out if l.startswith("PROGRESS ")]
        self.assertGreaterEqual(len(progress), 3)           # a line every 2 s while the tool runs
        pct = [int(l.split()[1]) for l in progress]
        self.assertEqual(pct, sorted(pct))
        self.assertGreater(pct[-2], pct[0])                 # it moved inside the phase
        self.assertEqual(pct[-1], 99)
        self.assertTrue(any("60 of 100" in l or "1 of 100" in l for l in progress))
        logs = [l for l in out if l.startswith("LOG ")]
        self.assertIn("LOG [1/100] Translating a", logs)    # the tool's own lines come through

    def test_a_failing_tool_returns_its_exit_code(self):
        code, out = bash(f'LIFT_LOG="{self.log}"; : >"$LIFT_LOG"; bad() {{ echo oops; exit 3; }}; phase x other 1 3 bad; echo "rc=$?"')
        self.assertEqual(out[-1], "rc=3")


if __name__ == "__main__":
    unittest.main()
