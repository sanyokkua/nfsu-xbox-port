# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
"""Scans a mounted DMG for game code and game data. Used by tests/dmg_no_game_code.sh.

    /usr/bin/python3 -IB tests/dmg_scan.py <mounted DMG folder> <disc: an image, or a folder of extracted files>

The disc is read through mac/xdvdfs.py when it is an image. Exit 0: clean. Exit 1: at least one FAIL line was printed.
Python 3.9 standard library only.
"""
import fnmatch
import hashlib
import os
import re
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.realpath(__file__)), "..", "mac"))
import xdvdfs  # noqa: E402

MIN_FILE = 64                 # smaller files (empty ones) collide with our own empty files
WINDOW = 64                   # bytes of one code window
STRIDE = 1024                 # windows start every STRIDE bytes: any 3 KB slice of the code holds two of them
MIN_DISTINCT = 24             # a window with fewer distinct byte values is padding and matches any binary
MIN_WINDOW_HITS = 2
LIFTED_NAMES_LIMIT = 150      # distinct sub_XXXXXXXX names; one lifted chunk has 250 to 400
KIT_MUST_HAVE = ("kit/bin/probe", "kit/bin/install_steps.sh", "kit/mac/xdvdfs.py", "kit/mac/xbe_check.py",
                 "kit/mac/copy_disc.py", "kit/lib/link.txt", "kit/lib/cflags.txt")
BAD_NAMES = ("*.xbe", "*.bin", "*.bun", "*.mad", "*.abk", "*.iso", "*.xiso", "*.icns", "*.pyc", "TRACKS", "FRONTEND",
             "recomp_dispatch*", "recomp_*.o", "nfsu1")
LIFTED_C = "recomp_*.c"
LIFTED_C_OK = "recomp_manual.c"   # the engine's hand-written file, in the kit's lift/com

failed = False


def bad(text):
    global failed
    failed = True
    print("FAIL: " + text)


def dmg_files(top):
    """Real files of the DMG as (absolute path, path inside the DMG); symbolic links (Applications) are not followed."""
    for folder, dirs, names in os.walk(top):
        for n in names:
            p = os.path.join(folder, n)
            if os.path.isfile(p) and not os.path.islink(p):
                yield p, os.path.relpath(p, top)


class Disc:
    """The disc's files, from an image or a folder: (path, size) pairs and a way to read each one."""

    def __init__(self, source):
        self._folder = source if os.path.isdir(source) else None
        self._image = None if self._folder else xdvdfs.open_disc(source)
        if self._folder:
            self.files = []
            for folder, _, names in os.walk(self._folder):
                for n in names:
                    p = os.path.join(folder, n)
                    self.files.append((os.path.relpath(p, self._folder).replace(os.sep, "/"), os.path.getsize(p)))
        else:
            self.files = [(e.path, e.size) for e in self._image.walk() if not e.is_dir]

    def chunks(self, rel):
        if self._image:
            return self._image.iter_file(rel, 1 << 20)
        return self._read_folder_file(os.path.join(self._folder, *rel.split("/")))

    @staticmethod
    def _read_folder_file(path):
        with open(path, "rb") as f:
            for block in iter(lambda: f.read(1 << 20), b""):
                yield block

    def read(self, rel):
        return b"".join(self.chunks(rel))


def code_of(xbe):
    """The bytes of every executable section of a default.xbe (.text and the library code next to it)."""
    base = struct.unpack_from("<I", xbe, 0x104)[0]
    count, table = struct.unpack_from("<II", xbe, 0x11C)
    code = b""
    for i in range(count):
        flags, _, _, raw, size = struct.unpack_from("<IIIII", xbe, table - base + i * 56)
        if flags & 4:
            code += xbe[raw:raw + size]
    return code


def code_windows(code):
    wins = [code[i:i + WINDOW] for i in range(0, len(code) - WINDOW, STRIDE)]
    return [w for w in wins if len(set(w)) >= MIN_DISTINCT]


def check_names(files, disc):
    disc_names = {os.path.basename(p).lower() for p, size in disc.files if size >= MIN_FILE}
    for _, rel in files:
        name = os.path.basename(rel)
        if any(fnmatch.fnmatchcase(name.lower(), pat.lower()) for pat in BAD_NAMES):
            bad("a game or generated file by name: " + rel)
        elif fnmatch.fnmatchcase(name, LIFTED_C) and name != LIFTED_C_OK:
            bad("lifted game code by name: " + rel)
        elif "__pycache__" in rel.split(os.sep):
            bad("a Python cache (it holds the builder's paths): " + rel)
        elif name.lower() in disc_names:
            bad("a file named like one on the disc: " + rel)


def check_kit_layout(files):
    rels = [rel.replace(os.sep, "/") for _, rel in files]
    for want in KIT_MUST_HAVE:
        if not any(r.endswith("/" + want) for r in rels):
            bad("the kit file is missing: " + want)


def check_content(files, disc):
    sizes = {}
    for rel, size in disc.files:
        if size >= MIN_FILE:
            h = hashlib.sha1()
            for block in disc.chunks(rel):
                h.update(block)
            sizes.setdefault(size, set()).add(h.hexdigest())
    xbe = disc.read("default.xbe")
    code = code_of(xbe)
    windows = code_windows(code)
    names = re.compile(rb"sub_[0-9A-F]{8}")
    home = os.path.expanduser("~").encode()
    for path, rel in files:
        with open(path, "rb") as f:
            data = f.read()
        if len(data) >= MIN_FILE and hashlib.sha1(data).hexdigest() in sizes.get(len(data), ()):
            bad("a file of the disc: " + rel)
        hits = sum(1 for w in windows if w in data)
        if hits >= MIN_WINDOW_HITS:
            bad("%d code windows of default.xbe in %s" % (hits, rel))
        found = len(set(names.findall(data)))
        if found > LIFTED_NAMES_LIMIT:
            bad("%d lifted function names in %s" % (found, rel))
        if home != b"/" and home in data:
            bad("the builder's home folder path in " + rel)
    print("checked %d files against %d disc files and %d code windows (%d KB of executable sections)" %
          (len(files), len(disc.files), len(windows), len(code) // 1024))


def main(argv):
    if len(argv) != 3:
        sys.exit(__doc__)
    top, disc = argv[1], Disc(argv[2])
    files = list(dmg_files(top))
    check_names(files, disc)
    check_kit_layout(files)
    check_content(files, disc)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
