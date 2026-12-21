# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
import hashlib
import importlib.util
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
PROBE = os.path.join(ROOT, "installer", "probe.py")
sys.path.insert(0, HERE)
import xdvdfs_build as B  # noqa: E402

FOLDERS = ["CARS", "FRONTEND", "GLOBAL", "LANGUAGES", "MEMCARD", "MOVIES", "SOUND", "TRACKS"]
KEYS = ["default.xbe"] + FOLDERS


def fake_xbe(title_id=0x45410047, sections=3):
    """A header-only XBE: enough for xbe_check to read the title ID and the section count (no game data)."""
    base, cert, at = 0x10000, 0x10000 + 0x200, 0x10000 + 0x300
    b = bytearray(0x400)
    b[0:4] = b"XBEH"
    struct.pack_into("<I", b, 0x104, base)
    struct.pack_into("<I", b, 0x118, cert)
    struct.pack_into("<II", b, 0x11C, sections, at)
    struct.pack_into("<I", b, 0x200 + 8, title_id)
    return bytes(b)


def disc_tree(xbe, folders=FOLDERS):
    t = {"default.xbe": xbe}
    for f in folders:
        t[f] = {"data.bin": b"x" * 10}
    return t


def load_probe():
    spec = importlib.util.spec_from_file_location("nfsu_probe", PROBE)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)

    def path(self, name):
        return os.path.join(self.tmp.name, name)

    def run_probe(self, target):
        p = subprocess.run(["/usr/bin/python3", "-I", PROBE, target], capture_output=True, text=True, timeout=60)
        self.assertEqual(p.returncode, 0, p.stderr)
        lines = p.stdout.strip().splitlines()
        self.assertEqual(len(lines), 1, p.stdout)
        return json.loads(lines[0])

    def make_image(self, tree, name="g.iso"):
        data, _ = B.build(tree)
        p = self.path(name)
        B.write_image(p, data)
        return p

    def make_folder(self, xbe, folders=FOLDERS, name="folder"):
        root = self.path(name)
        os.makedirs(root)
        if xbe is not None:
            with open(os.path.join(root, "default.xbe"), "wb") as f:
                f.write(xbe)
        for d in folders:
            os.makedirs(os.path.join(root, d))
            with open(os.path.join(root, d, "x.bin"), "wb") as f:
                f.write(b"x")
        return root

    def assertPlain(self, r):
        self.assertTrue(r["message"])
        self.assertLessEqual(r["message"].count(". "), 1)
        for k in ("verdict", "game_id", "game", "platform", "region", "edition", "kind", "size_bytes", "hash", "message",
                  "expected", "missing"):
            self.assertIn(k, r)


class ImageTests(Base):
    def test_wrong_game(self):
        r = self.run_probe(self.make_image(disc_tree(fake_xbe(title_id=0x4D530001))))
        self.assertEqual((r["verdict"], r["kind"]), ("wrong_game", "image"))
        self.assertEqual(r["game"], "Need for Speed: Underground")
        self.assertEqual(r["game_id"], "")                   # only a disc this port takes names the game
        self.assertEqual(r["platform"], "Xbox")
        self.assertPlain(r)

    def test_wrong_edition(self):
        r = self.run_probe(self.make_image(disc_tree(fake_xbe(sections=5))))
        self.assertEqual(r["verdict"], "wrong_edition")
        self.assertIn("USA", r["message"])
        self.assertEqual(r["hash"]["file"], "default.xbe")

    def test_hash_and_size(self):
        xbe = fake_xbe(title_id=1)
        p = self.make_image(disc_tree(xbe))
        r = self.run_probe(p)
        self.assertEqual(r["hash"], {"file": "default.xbe", "algo": "sha1", "value": hashlib.sha1(xbe).hexdigest()})
        self.assertEqual(r["size_bytes"], os.path.getsize(p))

    def test_not_an_xbe(self):
        r = self.run_probe(self.make_image(disc_tree(b"hello")))
        self.assertEqual(r["verdict"], "not_platform")

    def test_no_default_xbe(self):
        t = disc_tree(fake_xbe())
        del t["default.xbe"]
        r = self.run_probe(self.make_image(t))
        self.assertEqual(r["verdict"], "not_platform")
        self.assertPlain(r)

    def test_not_xdvdfs(self):
        p = self.path("other.iso")
        with open(p, "wb") as f:
            f.write(b"\0" * 300000)
        r = self.run_probe(p)
        self.assertEqual(r["verdict"], "not_platform")
        self.assertIn("Xbox disc image", r["message"])

    def test_zip_and_friends(self):
        z = self.path("game.zip")
        with zipfile.ZipFile(z, "w") as zf:
            zf.writestr("a.txt", "hi")
        for name in ("game.7z", "game.rar"):
            with open(self.path(name), "wb") as f:
                f.write(b"junk")
        for p in (z, self.path("game.7z"), self.path("game.rar")):
            r = self.run_probe(p)
            self.assertEqual(r["verdict"], "not_platform", p)
            self.assertEqual(r["message"], "This is not a disc image. Drop an Xbox disc image (.iso, .xiso, .bin/.cue) "
                                           "or a folder with the game's files.")

    def test_truncated_is_unreadable(self):
        p = self.make_image(disc_tree(fake_xbe()))
        with open(p, "r+b") as f:
            f.truncate(33 * 2048 + 100)
        r = self.run_probe(p)
        self.assertEqual(r["verdict"], "unreadable")
        self.assertPlain(r)

    def test_missing_path(self):
        r = self.run_probe(self.path("nothing.iso"))
        self.assertEqual(r["verdict"], "unreadable")

    def test_cue_bin(self):
        data, _ = B.build(disc_tree(fake_xbe(title_id=7)))
        with open(self.path("g.bin"), "wb") as f:
            f.write(B.to_raw(data, 1))
        with open(self.path("g.cue"), "w") as f:
            f.write('FILE "g.bin" BINARY\n  TRACK 01 MODE1/2352\n')
        for p in (self.path("g.cue"), self.path("g.bin")):
            self.assertEqual(self.run_probe(p)["verdict"], "wrong_game")

    def test_no_arguments(self):
        p = subprocess.run(["/usr/bin/python3", "-I", PROBE], capture_output=True, text=True)
        self.assertEqual(json.loads(p.stdout)["verdict"], "unreadable")

    def test_writes_nothing(self):
        p = self.make_image(disc_tree(fake_xbe()))
        before = sorted((n, os.stat(os.path.join(self.tmp.name, n)).st_mtime_ns) for n in os.listdir(self.tmp.name))
        self.run_probe(p)
        after = sorted((n, os.stat(os.path.join(self.tmp.name, n)).st_mtime_ns) for n in os.listdir(self.tmp.name))
        self.assertEqual(before, after)


class OkMappingTests(Base):
    def test_ok_when_the_check_passes(self):
        probe = load_probe()
        probe.xbe_check.check = lambda b: (0, "fine")
        r = probe.probe(self.make_image(disc_tree(fake_xbe())))
        self.assertEqual(r["verdict"], "ok")
        self.assertEqual((r["region"], r["edition"]), ("USA (NTSC-U)", "title 45410047"))
        self.assertEqual(r["game_id"], "nfsu1")              # installer.json games[].id
        self.assertEqual(r["message"], "")
        r = probe.probe(self.make_folder(fake_xbe()))
        self.assertEqual((r["verdict"], r["kind"]), ("ok", "folder"))

    def test_other_exception_is_unreadable(self):
        probe = load_probe()

        def boom(b):
            raise RuntimeError("x")
        probe.xbe_check.check = boom
        self.assertEqual(probe.probe(self.make_image(disc_tree(fake_xbe())))["verdict"], "unreadable")

    def test_import_from_kit_layout(self):
        kit = self.path("kit")
        os.makedirs(os.path.join(kit, "bin"))
        os.makedirs(os.path.join(kit, "mac"))
        for src, dst in (("installer/probe.py", "bin/probe"), ("mac/xbe_check.py", "mac/xbe_check.py"),
                         ("mac/xdvdfs.py", "mac/xdvdfs.py")):
            with open(os.path.join(ROOT, src), "rb") as f, open(os.path.join(kit, dst), "wb") as g:
                g.write(f.read())
        p = subprocess.run(["/usr/bin/python3", "-I", os.path.join(kit, "bin", "probe"),
                            self.make_image(disc_tree(fake_xbe(title_id=7)))], capture_output=True, text=True)
        self.assertEqual(json.loads(p.stdout)["verdict"], "wrong_game", p.stderr)


class FolderTests(Base):
    def test_complete_folder(self):
        r = self.run_probe(self.make_folder(fake_xbe(title_id=7)))
        self.assertEqual((r["verdict"], r["kind"]), ("wrong_game", "folder"))
        self.assertEqual(r["expected"], KEYS)
        self.assertEqual(r["missing"], [])
        self.assertEqual(r["size_bytes"], len(fake_xbe()) + 8)

    def test_case_does_not_matter(self):
        root = self.make_folder(fake_xbe(title_id=7), folders=[f.lower() for f in FOLDERS])
        self.assertEqual(self.run_probe(root)["verdict"], "wrong_game")

    def test_missing_piece(self):
        r = self.run_probe(self.make_folder(fake_xbe(), folders=FOLDERS[:-2]))
        self.assertEqual(r["verdict"], "incomplete")
        self.assertEqual(r["missing"], ["SOUND", "TRACKS"])
        self.assertEqual(r["expected"], KEYS)
        self.assertPlain(r)

    def test_missing_xbe(self):
        r = self.run_probe(self.make_folder(None))
        self.assertEqual((r["verdict"], r["missing"]), ("incomplete", ["default.xbe"]))

    def test_all_missing(self):
        root = self.path("empty")
        os.makedirs(root)
        with open(os.path.join(root, "notes.txt"), "w") as f:
            f.write("hi")
        r = self.run_probe(root)
        self.assertEqual(r["verdict"], "not_platform")
        self.assertPlain(r)

    def test_symlink_anywhere(self):
        root = self.make_folder(fake_xbe(title_id=7))
        os.symlink("/etc/hosts", os.path.join(root, "CARS", "link"))
        r = self.run_probe(root)
        self.assertEqual(r["verdict"], "unreadable")
        self.assertIn("link", r["message"].lower())

    def test_symlinked_folder(self):
        root = self.make_folder(fake_xbe(title_id=7))
        os.symlink(self.tmp.name, os.path.join(root, "loop"))
        self.assertEqual(self.run_probe(root)["verdict"], "unreadable")


if __name__ == "__main__":
    unittest.main()
