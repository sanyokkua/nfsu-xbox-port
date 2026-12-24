# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
"""NFS Underground's entry in the game catalog: the only game of this repo, its title id, title and section headers.

Run: /usr/bin/python3 -IB -m unittest discover -s games/nfsu/tests -p 'test_*.py'
"""
import importlib.util
import json
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tests"))
import test_probe as shared  # noqa: E402


class NfsuCatalog(shared.ProbeCase):
    def test_game_catalog(self):
        spec = importlib.util.spec_from_file_location("xbe_check", shared.CHECK)
        check = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(check)
        games = check.load_games()
        self.assertEqual([game["id"] for game in games], ["nfsu"])
        self.assertEqual([int(game["xbe"]["title_id"], 16) for game in games], [0x45410047])
        self.assertEqual([game["prefix"] for game in games], ["NFSU1"])    # NFSU1_SEED in the docs

    def test_real_section_headers_with_fake_data_are_refused(self):
        game = json.loads((shared.ROOT / "games/nfsu/game.json").read_text())
        sections = [(name, bytes(size), digest) for name, size, digest in game["xbe"]["sections"]]
        result = self.run_probe(self.image(shared.B.fake_xbe(int(game["xbe"]["title_id"], 16), sections)))
        self.assertEqual((result["verdict"], result["game_id"], result["game"]),
                         ("wrong_edition", "nfsu", "NFS Underground"))
        self.assertIn("a modified executable", result["message"])


if __name__ == "__main__":
    unittest.main()
