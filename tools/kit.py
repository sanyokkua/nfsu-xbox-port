#!/usr/bin/env -S python3 -IB
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
"""Fills the installer's kit folder with what the player's Mac needs to build the game.

    python3 -IB tools/kit.py <build dir> <kit dir>

Writes three folders into <kit dir> (it replaces them, and touches nothing else there):

    lift/  the lifter's Python tools and templates, plus the three engine files its driver reads
    py/    the capstone package (the lifter runs on the Command Line Tools' python3)
    lib/   the runtime objects and static libraries, cflags.txt and link.txt

The build dir is the release build made by tools/build_release.sh. No game code goes in: the lifted chunks are made
on the player's Mac by mac/build_game.sh. In link.txt, @KIT@ stands for the kit folder and @FW@ for the folder
that holds the SDL dylibs.
"""
import glob
import os
import re
import shlex
import shutil
import subprocess
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
ENGINE = os.path.join(REPO, "engine")
TARGET = "nfsu2_recomp"
CHUNK_SRC = "/gen/recomp_0000.c"

SKIP_NAMES = ("output", "tests", "conformance", "new-game", "*.xbe", "__pycache__", "*.pyc", ".pytest_cache")
ENGINE_FILES = ("tools/regen.sh", "config/seed_functions.json", "src/nfsu1_hooks.c")
# compile options that take a value, and the ones that only matter for the build's own dependency tracking
VALUE_OPTS = {"-MT", "-MF", "-o", "-c", "-I", "-isystem"}
LOOSE_OPTS = {"-MD"}
# link options the player's link step sets itself
OWN_LINK_OPTS = {"-O2", "-O3", "-g", "-DNDEBUG", "-arch", "arm64"}
OWN_LINK_PREFIXES = ("-Wl,-rpath", "-mmacosx-version-min", "-Wl,-search_paths_first", "-Wl,-headerpad")


def fresh_dir(path):
    shutil.rmtree(path, ignore_errors=True)
    os.makedirs(path)


def copy_lifter(kit):
    skip = shutil.ignore_patterns(*SKIP_NAMES)
    lift = os.path.join(kit, "lift")
    for name in ("tools", "templates"):
        shutil.copytree(os.path.join(ENGINE, "xboxrecomp", name), os.path.join(lift, name), ignore=skip)
    for rel in ENGINE_FILES:
        dst = os.path.join(lift, "com", rel)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copy2(os.path.join(ENGINE, rel), dst)


def copy_capstone(kit):
    found = glob.glob(os.path.join(REPO, ".venv", "lib", "python3*", "site-packages", "capstone"))
    if not found:
        sys.exit("capstone is not in .venv (python3 -m venv .venv && .venv/bin/pip install 'capstone<6')")
    package = found[0]
    dest = os.path.join(kit, "py", "capstone")
    shutil.copytree(package, dest, ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
    meta = os.path.dirname(package)
    licences = glob.glob(os.path.join(meta, "capstone-*.dist-info", "*LICENSE*"))
    licences += glob.glob(os.path.join(meta, "capstone-*.dist-info", "licenses", "*"))
    for path in licences:
        shutil.copy2(path, os.path.join(dest, "LICENSE.TXT"))


def build_commands(build):
    out = subprocess.run(["ninja", "-C", build, "-t", "commands", TARGET], capture_output=True, text=True, check=True)
    return out.stdout.strip().splitlines()


def chunk_flags(commands):
    """The flags the build compiles a lifted chunk with, minus the include paths and the dependency output."""
    words = shlex.split(next(c for c in commands if CHUNK_SRC in c))[1:]
    flags, it = [], iter(words)
    for w in it:
        if w in VALUE_OPTS:
            next(it, None)
        elif w in LOOSE_OPTS or w.startswith(("-I", "-isystem")):
            continue
        else:
            flags.append(w)
    return flags


def link_words(commands):
    words = shlex.split(commands[-1].split("&&")[1])
    cut = words.index("-o")
    return words[1:cut] + words[cut + 2:]


def copy_link_inputs(build, lib, words):
    """Copy the objects and archives the link needs into lib/; return the rewritten link arguments."""
    objects, rest, archives = [], [], {}
    for w in words:
        if w.endswith(".o"):
            if "/gen/" not in w:
                name = w.split(TARGET + ".dir/")[-1].replace("/", "_")
                shutil.copy2(os.path.join(build, w), os.path.join(lib, name))
                objects.append("@KIT@/lib/" + name)
            continue
        if w in OWN_LINK_OPTS or w.startswith(OWN_LINK_PREFIXES):
            continue
        m = re.match(r"(-Wl,-force_load,)?(.+\.a)$", w)
        if m:
            path = m.group(2) if os.path.isabs(m.group(2)) else os.path.join(build, m.group(2))
            base = os.path.basename(path)
            if base not in archives:
                archives[base] = path
                shutil.copy2(path, os.path.join(lib, base))
            w = (m.group(1) or "") + "@KIT@/lib/" + base
        elif w.endswith(".dylib"):
            w = "@FW@/" + os.path.basename(w)
        rest.append(w)
    return objects, rest, archives


def write_lines(path, lines):
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")


def main(argv):
    if len(argv) != 3:
        sys.exit(__doc__)
    build, kit = os.path.abspath(argv[1]), os.path.abspath(argv[2])
    for sub in ("lift", "py", "lib"):
        fresh_dir(os.path.join(kit, sub))
    copy_lifter(kit)
    copy_capstone(kit)

    commands = build_commands(build)
    lib = os.path.join(kit, "lib")
    flags = chunk_flags(commands)
    write_lines(os.path.join(lib, "cflags.txt"), flags)
    objects, rest, archives = copy_link_inputs(build, lib, link_words(commands))
    write_lines(os.path.join(lib, "link.txt"), objects + rest)
    # debug info would put the builder's folders into the objects
    for name in os.listdir(lib):
        if name.endswith((".a", ".o")):
            subprocess.run(["strip", "-S", os.path.join(lib, name)], check=True, capture_output=True)
    print("kit: %s: %d objects, %d libraries, %d link args, %d cflags" %
          (kit, len(objects), len(archives), len(rest), len(flags)))


if __name__ == "__main__":
    main(sys.argv)
