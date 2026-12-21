#!/usr/bin/python3 -IB
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
"""The port's probe: `probe <path>` reads a disc image or a folder of game files and prints one JSON object
(porting kit docs/release-and-installer.md section 2.3). Read-only: it writes nothing anywhere.
Python 3.9 standard library only; run it as `/usr/bin/python3 -IB`.

Sources: an Xbox disc image (.iso, .xiso, .bin with 2048 or 2352 byte sectors, .cue) or a folder of the game's files.
default.xbe is checked with mac/xbe_check.py (section digests, because disc dumps differ in a few media-patched bytes).

Where it finds its helpers (xdvdfs.py, xbe_check.py): in the folder `mac/` next to this file's folder.
  repo:        installer/probe.py   with  mac/xdvdfs.py, mac/xbe_check.py
  kit in DMG:  kit/bin/probe        with  kit/mac/xdvdfs.py, kit/mac/xbe_check.py
Both are "../mac" from this file, and `-I` does not put the script's folder on sys.path, so it is added here.
"""
import hashlib
import json
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.realpath(__file__)), "..", "mac"))
import xbe_check  # noqa: E402
import xdvdfs  # noqa: E402

GAME_ID = "nfsu1"  # installer.json games[].id
GAME = "Need for Speed: Underground"
PLATFORM = "Xbox"
REGION = "USA (NTSC-U)"
EDITION = "title 45410047"
MAIN_EXE = "default.xbe"
# Key paths of a complete copy of the USA disc: default.xbe and the top-level folders (taken from the real disc).
EXPECTED = [MAIN_EXE, "CARS", "FRONTEND", "GLOBAL", "LANGUAGES", "MEMCARD", "MOVIES", "SOUND", "TRACKS"]
MAX_XBE = 64 * 1024 * 1024  # the real default.xbe is about 3 MB

NOT_IMAGE = ("This is not a disc image. Drop an Xbox disc image (.iso, .xiso, .bin/.cue) "
             "or a folder with the game's files.")
ARCHIVES = (".zip", ".7z", ".rar")


def result(verdict, **more):
    base = {"verdict": verdict, "game_id": GAME_ID if verdict == "ok" else "", "game": GAME, "platform": PLATFORM, "region": "", "edition": "", "kind": "",
            "size_bytes": 0, "hash": None, "message": "", "expected": [], "missing": []}
    base.update(more)
    return base


def judge_xbe(data, **base):
    """The verdict for the bytes of default.xbe (base: kind, size_bytes, expected, missing)."""
    base["hash"] = {"file": MAIN_EXE, "algo": "sha1", "value": hashlib.sha1(data).hexdigest()}
    try:
        code, _msg = xbe_check.check(data)
    except Exception:
        return result("unreadable", message="default.xbe could not be checked. The files may be damaged.", **base)
    if code == 0:
        return result("ok", region=REGION, edition=EDITION, **base)
    if code == 5:
        return result("wrong_edition", message="This is Need for Speed: Underground, but not the USA edition. "
                      "This port supports only the USA disc (%s)." % EDITION, **base)
    if code == 4:
        return result("wrong_game", message="This is an Xbox game, but not Need for Speed: Underground (USA).", **base)
    return result("not_platform", message="default.xbe is not an Xbox program, so this is not an Xbox game disc. "
                  "Expected the USA disc of Need for Speed: Underground.", **base)


def probe_image(path):
    kind = "image"
    size = os.path.getsize(path)
    try:
        with xdvdfs.open_disc(path) as disc:
            files = {e.path.lower(): e for e in disc.walk() if not e.is_dir}
            entry = files.get(MAIN_EXE)
            if entry is None:
                return result("not_platform", kind=kind, size_bytes=size, message="This is an Xbox disc, but it has no "
                              "default.xbe. Expected the USA disc of Need for Speed: Underground.")
            if entry.size > MAX_XBE:
                return result("not_platform", kind=kind, size_bytes=size,
                              message="default.xbe is too large to be an Xbox program. "
                                      "Expected the USA disc of Need for Speed: Underground.")
            data = disc.read_file(MAIN_EXE)
    except xdvdfs.DiscError as e:
        if e.not_xdvdfs:
            return result("not_platform", kind=kind, size_bytes=size, message=NOT_IMAGE)
        return result("unreadable", kind=kind, size_bytes=size, message="%s. Check that the whole image was copied." % str(e).rstrip("."))
    return judge_xbe(data, kind=kind, size_bytes=size)


def probe_folder(path):
    kind = "folder"
    size = 0
    for root, dirs, files in os.walk(path):
        for n in dirs + files:
            if os.path.islink(os.path.join(root, n)):
                return result("unreadable", kind=kind, message="The folder holds a symbolic link (%s). "
                              "Copy the real files into the folder and try again." % n)
        for n in files:
            size += os.path.getsize(os.path.join(root, n))
    top = {n.lower(): n for n in os.listdir(path)}
    missing = [k for k in EXPECTED if k.lower() not in top]
    base = dict(kind=kind, size_bytes=size, expected=EXPECTED, missing=missing)
    if len(missing) == len(EXPECTED):
        return result("not_platform", message="This folder does not hold Need for Speed: Underground. "
                      "Expected default.xbe and the folders %s." % ", ".join(EXPECTED[1:]), **base)
    if missing:
        return result("incomplete", message="This looks like Need for Speed: Underground, but %s %s missing."
                      % (", ".join(missing), "is" if len(missing) == 1 else "are"), **base)
    xbe = os.path.join(path, top[MAIN_EXE])
    if not os.path.isfile(xbe) or os.path.getsize(xbe) > MAX_XBE:
        return result("not_platform", message="default.xbe is not a usable Xbox program. "
                      "Expected the USA disc of Need for Speed: Underground.", **base)
    with open(xbe, "rb") as f:
        data = f.read()
    return judge_xbe(data, **base)


def probe(path):
    try:
        if os.path.isdir(path):
            return probe_folder(path)
        if not os.path.exists(path):
            return result("unreadable", message="This could not be found. Check the path and try again.")
        if path.lower().endswith(ARCHIVES):
            return result("not_platform", kind="image", message=NOT_IMAGE)
        return probe_image(path)
    except Exception:
        return result("unreadable", message="This could not be read. Check that you may open it and that it is not damaged.")


def main(argv):
    if len(argv) != 2:
        print(json.dumps(result("unreadable", message="No path was given.")))
        return 0
    print(json.dumps(probe(argv[1])))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
