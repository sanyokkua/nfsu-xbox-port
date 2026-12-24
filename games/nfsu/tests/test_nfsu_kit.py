# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
"""NFS Underground's lift files in the porting kit (tools/kit.py): the required ones only.

Run: /usr/bin/python3 -IB -m unittest discover -s games/nfsu/tests -p 'test_*.py'
"""
import importlib.util
import os
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("kit", os.path.join(HERE, "..", "..", "..", "tools", "kit.py"))
kit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(kit)


class NfsuGameFiles(unittest.TestCase):
    def test_game_files_go_into_the_folder_main_made_fresh(self):
        with tempfile.TemporaryDirectory() as k:
            kit.fresh_dir(os.path.join(k, "games", "nfsu", "lift"))   # as main() does first
            kit.copy_game_files("nfsu", k)
            self.assertEqual(sorted(os.listdir(os.path.join(k, "games", "nfsu", "lift"))), sorted(kit.GAME_FILES))


if __name__ == "__main__":
    unittest.main()
