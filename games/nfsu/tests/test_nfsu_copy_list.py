# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
"""NFS Underground's real copy list (games/nfsu/game.json), run through the shared tests of tests/test_copy_disc.py.

Run: /usr/bin/python3 -IB -m unittest discover -s games/nfsu/tests -p 'test_*.py'
"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tests"))
import test_copy_disc as shared  # noqa: E402

FOLDERS = ["CARS", "FRONTEND", "GLOBAL", "LANGUAGES", "MEMCARD", "MOVIES", "SOUND", "TRACKS"]


class NfsuCopyList(shared.GameListTests):
    GAME = "nfsu"
    DISC = dict({name: {"a.bin": name.encode()} for name in FOLDERS},
                **{"default.xbe": b"XBEH" + b"\x01" * 100, "update.xbe": b"XBEH-update", "dashupdate.xbe": b"XBEH-dash",
                   "$SystemUpdate": {"u.bin": b"u"}})
    COPIED = sorted([name + "/a.bin" for name in FOLDERS] + ["default.xbe"])
    FOLDER = tuple([(name.lower() + "/a.bin", b"a") for name in FOLDERS] + [("default.xbe", b"X"), ("update.xbe", b"U")])
    FOLDER_COPIED = sorted([name.lower() + "/a.bin" for name in FOLDERS] + ["default.xbe"])
    REQUIRED = "TRACKS"

    def tool(self):
        return shared.COPY


if __name__ == "__main__":
    unittest.main()
