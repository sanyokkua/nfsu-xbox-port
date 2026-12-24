# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
"""NFS Underground's upgrade from 0.1.x and 0.2.x (games/nfsu/installer/), run by the shared installer/install_steps.sh.

Run: /usr/bin/python3 -IB -m unittest discover -s games/nfsu/tests -p 'test_*.py'
"""
import importlib.util
import os
import re
import shutil
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tests"))
from test_install_steps import Base, bash, read, write  # noqa: E402

INSTALLER = os.path.join(HERE, "..", "installer")
spec = importlib.util.spec_from_file_location("nfsu_migrate", os.path.join(INSTALLER, "migrate_settings.py"))
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)

OLD_024 = """; NFS Underground
NFSU2_FULLSCREEN=0
NFSU2_SCREEN=4:3
NFSU2_FPS_COUNTER=1
NFSU2_FPS_CORNER=bottom_right
NFSU2_FPS_SIZE=large
NFSU2_DETAIL_DISTANCE=8
NFSU2_GAMMA=warm
NFSU2_EFFECTS=bloom
NFSU2_VOLUME=30
NFSU2_FPS60=1
NFSU2_KEYBOARD=2
key.start=O
key.lstick_x.negative=Left
"""
NEW_024 = (OLD_024.replace("NFSU2_FPS60", "NFSU1_FPS60").replace("NFSU2_DETAIL", "NFSU1_DETAIL")
           .replace("NFSU2_", "RECOMP_"))


class Convert(unittest.TestCase):
    def test_every_choice_of_a_0_2_4_file_is_kept(self):
        self.assertEqual(m.merge(OLD_024, "")[0], NEW_024)

    def test_0_1_keys(self):
        old = "fullscreen=0\nscreen=fit\ngamma=modern\neffects=ssao\nvolume=70\nkeyboard=0\nfps_counter=1\nfps=60\n"
        self.assertEqual(m.merge(old, "")[0],
                         "RECOMP_FULLSCREEN=0\nRECOMP_SCREEN=fit\nRECOMP_GAMMA=modern\nRECOMP_EFFECTS=bloom\n"
                         "RECOMP_VOLUME=70\nRECOMP_KEYBOARD=0\nRECOMP_FPS_COUNTER=1\n")

    def test_the_old_frame_rate_never_turns_the_60_fps_tweak_on(self):
        self.assertEqual(m.merge("fps=60\nNFSU2_FPS_CAP=60\n", "")[0], "")

    def test_the_newer_name_wins_in_one_file(self):
        self.assertEqual(m.merge("gamma=warm\nNFSU2_GAMMA=modern\nRECOMP_GAMMA=original\n", "")[0], "RECOMP_GAMMA=original\n")
        self.assertEqual(m.merge("NFSU2_GAMMA=modern\ngamma=warm\n", "")[0], "RECOMP_GAMMA=modern\n")

    def test_a_later_choice_wins_over_the_copy_taken_before_the_update(self):
        self.assertEqual(m.merge("NFSU2_GAMMA=warm\nNFSU2_VOLUME=30\n", "RECOMP_GAMMA=modern\nkey.a=J\n")[0],
                         "RECOMP_VOLUME=30\nRECOMP_GAMMA=modern\nkey.a=J\n")

    def test_enter_leaves_start_when_it_was_only_the_old_default(self):
        """Early 0.2.x wrote every key. Start was on Enter too, which selected and paused in one press."""
        self.assertEqual(m.merge("key.a=Return|Keypad Enter\nkey.start=P|Return|Keypad Enter\n", "")[0],
                         "key.a=Return|Keypad Enter\n")
        self.assertEqual(m.merge("key.start=O|Return\n", "")[0], "key.start=O|Return\n")    # the player's own choice

    def test_lines_it_does_not_know_stay(self):
        self.assertEqual(m.merge("; a note\nother=1\nNFSU2_GAMMA=warm\n", "")[0], "; a note\nother=1\nRECOMP_GAMMA=warm\n")

    def test_every_new_key_is_one_of_the_settings_menu(self):
        table = read(os.path.join(HERE, "..", "options.cpp"))
        keys = set(re.findall(r'"((?:RECOMP|NFSU1)_[A-Z0-9_]+)", k_', table))
        self.assertEqual(set(m.RENAMED.values()), keys)


class Upgrade(Base):
    def setUp(self):
        super().setUp()
        kit = os.path.join(self.t, "kit")
        write(os.path.join(kit, "games", "nfsu", "game.json"), '{"title": "NFS Underground"}')
        shutil.copytree(INSTALLER, os.path.join(kit, "games", "nfsu", "installer"))
        self.env = dict(self.env, PORT_KIT=kit, PORT_GAME="nfsu")
        self.player = os.path.join(self.env["HOME"], "Library", "Application Support", "NFS Underground", "player")
        self.ini = os.path.join(self.player, "settings.ini")
        os.makedirs(os.path.dirname(self.env["PORT_APP"]), exist_ok=True)

    def finish(self):
        write(os.path.join(self.env["PORT_WORK"], "app.new", "new.txt"), "n")
        rc, out = bash("step_finish", self.env)
        self.assertEqual(rc, 0, out)
        return out

    def pending(self):
        return os.path.exists(os.path.join(os.path.dirname(self.player), "migrate.pending"))

    def test_a_0_2_4_player_keeps_settings_game_options_and_saves(self):
        write(self.ini, OLD_024)
        write(os.path.join(self.player, "nfsu1x_options.txt"), "scale=250\n")
        save = os.path.join(self.env["PORT_SAVES"], "xboxrecomp", "UDATA", "45410047", "P", "P.nfs")
        write(save, "save")
        self.finish()
        self.assertEqual(read(self.ini), NEW_024)
        self.assertEqual(read(os.path.join(self.player, "nfsu1x_options.txt")), "scale=250\n")
        self.assertEqual(read(save), "save")
        self.assertEqual(read(os.path.join(self.player, "settings-before-0.2.5.ini")), OLD_024)
        self.assertFalse(self.pending() or os.path.exists(self.ini + ".old"))

    def test_a_second_run_keeps_what_was_changed_since(self):
        write(self.ini, OLD_024)
        self.finish()
        later = "; NFS Underground\nRECOMP_VOLUME=80\n"
        write(self.ini, later)
        self.finish()
        self.assertEqual(read(self.ini), later)
        self.assertEqual(read(os.path.join(self.player, "settings-before-0.2.5.ini")), OLD_024)

    def test_a_failed_move_is_finished_by_the_next_install_and_keeps_the_later_choices(self):
        write(self.ini, "NFSU2_GAMMA=warm\nNFSU2_VOLUME=30\n")
        blocker = self.ini + ".migrate.tmp"
        os.makedirs(blocker)
        self.finish()
        self.assertTrue(self.pending())
        write(self.ini, "; NFS Underground\nRECOMP_VOLUME=80\n")       # the new app saved: it does not know the old keys
        os.rmdir(blocker)
        self.finish()
        self.assertEqual(m.read_ini(read(self.ini)), {"RECOMP_GAMMA": "warm", "RECOMP_VOLUME": "80"})
        self.assertFalse(self.pending() or os.path.exists(self.ini + ".old"))

    def test_a_copy_left_by_a_stopped_install_does_not_undo_a_later_reset(self):
        """The old app went on after the copy; Volume is back at its default, which leaves the file."""
        write(self.ini + ".old", "NFSU2_GAMMA=warm\nNFSU2_VOLUME=30\n")
        write(self.ini, "NFSU2_GAMMA=modern\n")
        self.finish()
        self.assertEqual(read(self.ini), "RECOMP_GAMMA=modern\n")
        self.assertFalse(self.pending() or os.path.exists(self.ini + ".old"))

    def test_saves_of_0_1_are_copied_and_never_replace_a_newer_one(self):
        data, saves = self.env["PORT_DATA"], os.path.join(self.env["PORT_SAVES"], "xboxrecomp")
        write(os.path.join(data, "UDATA", "45410047", "A", "A.nfs"), "old a")
        write(os.path.join(data, "UDATA", "45410047", "B", "B.nfs"), "old b")
        write(os.path.join(data, "TDATA", "45410047", "t.bin"), "t")
        write(os.path.join(saves, "UDATA", "45410047", "A", "A.nfs"), "new a")
        self.finish()
        self.assertEqual(read(os.path.join(saves, "UDATA", "45410047", "A", "A.nfs")), "new a")
        self.assertEqual(read(os.path.join(saves, "UDATA", "45410047", "B", "B.nfs")), "old b")
        self.assertEqual(read(os.path.join(saves, "TDATA", "45410047", "t.bin")), "t")
        self.assertEqual(read(os.path.join(data, "UDATA", "45410047", "A", "A.nfs")), "old a")   # the old files stay
        self.assertFalse(self.pending())

    def test_a_save_that_cannot_be_copied_stays_pending(self):
        write(os.path.join(self.env["PORT_DATA"], "UDATA", "s.nfs"), "s")
        blocker = os.path.join(self.env["PORT_SAVES"], "xboxrecomp")
        write(blocker, "a file where the save folder goes")
        self.finish()
        self.assertTrue(self.pending())
        os.remove(blocker)
        self.finish()
        self.assertEqual(read(os.path.join(blocker, "UDATA", "s.nfs")), "s")
        self.assertFalse(self.pending())

    def test_a_fresh_install_has_nothing_to_move(self):
        os.makedirs(self.env["PORT_DATA"], exist_ok=True)
        self.finish()
        self.assertFalse(os.path.exists(self.env["PORT_SAVES"]))
        self.assertFalse(os.path.exists(self.ini) or self.pending())


if __name__ == "__main__":
    unittest.main()
