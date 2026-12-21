# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
"""Tests of installer/install_steps.sh: the settings and saves migration, the app swap, the rebuild disc check.

The script only defines functions when it is sourced, so each test sources it in bash with PORT_* pointing at a
temporary folder. Run: /usr/bin/python3 -IB -m unittest discover -s tests -p 'test_*.py'
"""
import os
import subprocess
import tempfile
import unittest

SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "installer", "install_steps.sh")
OLD_KEYS = ["fullscreen", "screen", "gamma", "effects", "volume", "keyboard", "fps_counter"]


def bash(code, env):
    """Source the script, run `code`; (exit code, stdout lines)."""
    full = dict(os.environ, **env)
    r = subprocess.run(["/bin/bash", "-c", 'source "$1"; ' + code, "_", SCRIPT], env=full, capture_output=True,
                       text=True)
    return r.returncode, r.stdout.splitlines()


def write(path, text=""):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)


def read(path):
    with open(path) as f:
        return f.read()


class Base(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.t = os.path.realpath(self._tmp.name)
        self.env = {
            "HOME": os.path.join(self.t, "home"),
            "PORT_DATA": os.path.join(self.t, "game"),
            "PORT_SAVES": os.path.join(self.t, "saves"),
            "PORT_WORK": os.path.join(self.t, "game", "work"),
            "PORT_APP": os.path.join(self.t, "apps", "NFS Underground.app"),
            "PORT_MODE": "rebuild",
        }


class SettingsTable(unittest.TestCase):
    def test_the_table_lists_every_old_key(self):
        _, lines = bash('for e in "${SETTINGS_MAP[@]}"; do echo "${e%% *}"; done', {})
        self.assertEqual(lines, OLD_KEYS)

    def test_every_new_key_is_a_key_of_the_settings_menu(self):
        # the menu's keys keep the NFSU2_ names of the shared glue (nfsu1_options.cpp), so the NFSU2_* names are right
        _, lines = bash('for e in "${SETTINGS_MAP[@]}" "${SETTINGS_DROPPED[@]}"; do echo "${e#* }"; done', {})
        table = read(os.path.join(os.path.dirname(SCRIPT), "..", "engine", "src", "overlay", "nfsu1_options.cpp"))
        new = lines[:len(OLD_KEYS)]
        self.assertTrue(all(k.startswith("NFSU2_") for k in new))
        for k in new:
            self.assertIn('"%s"' % k, table)
        for k in lines[len(OLD_KEYS):]:                      # dropped keys are no row's key any more
            self.assertNotIn('"%s"' % k, table)


class MigrateSettings(Base):
    def run_migration(self, text, table):
        ini = os.path.join(self.t, "player", "settings.ini")
        write(ini, text)
        code = "SETTINGS_MAP=(%s); migrate_settings \"%s\"" % (" ".join('"%s"' % e for e in table), ini)
        rc, out = bash(code, self.env)
        self.assertEqual(rc, 0)
        return ini, out

    def test_renames_old_keys_and_keeps_the_rest(self):
        ini, out = self.run_migration("gamma=modern\nvolume=7\nother=1\n", ["gamma picture_gamma"])
        self.assertEqual(read(ini), "picture_gamma=modern\nvolume=7\nother=1\n")
        self.assertTrue(any(l.startswith("LOG ") and "picture_gamma" in l for l in out))
        self.assertFalse(os.path.exists(ini + ".part"))

    def test_running_twice_changes_nothing_more(self):
        ini, _ = self.run_migration("gamma=modern\n", ["gamma picture_gamma"])
        once = read(ini)
        bash('SETTINGS_MAP=("gamma picture_gamma"); migrate_settings "%s"' % ini, self.env)
        self.assertEqual(read(ini), once)

    def test_the_new_key_wins_over_a_stale_old_one(self):
        ini, _ = self.run_migration("gamma=old\npicture_gamma=new\n", ["gamma picture_gamma"])
        self.assertEqual(read(ini), "picture_gamma=new\n")

    def test_the_old_frame_rate_is_dropped_so_the_game_starts_at_30(self):
        ini = os.path.join(self.t, "settings.ini")
        write(ini, "fps=60\ngamma=modern\nNFSU2_FPS_CAP=60\n")
        rc, out = bash('migrate_settings "%s"; migrate_settings "%s"' % (ini, ini), self.env)
        self.assertEqual((rc, read(ini)), (0, "NFSU2_GAMMA=modern\n"))
        self.assertEqual(len([l for l in out if l.startswith("LOG Settings: dropped")]), 2)

    def test_the_real_table_renames_all_seven_keys_and_keeps_values(self):
        ini = os.path.join(self.t, "settings.ini")
        write(ini, "".join("%s=v_%s\n" % (k, k) for k in OLD_KEYS) + "blur=1\n")
        rc, _ = bash('migrate_settings "%s"; migrate_settings "%s"' % (ini, ini), self.env)
        want = ["NFSU2_FULLSCREEN", "NFSU2_SCREEN", "NFSU2_GAMMA", "NFSU2_EFFECTS", "NFSU2_VOLUME",
                "NFSU2_KEYBOARD", "NFSU2_FPS_COUNTER"]
        text = "".join("%s=v_%s\n" % (n, k) for n, k in zip(want, OLD_KEYS)) + "blur=1\n"
        self.assertEqual((rc, read(ini)), (0, text))

    def test_bloom_and_ao_becomes_bloom(self):
        """Bloom + AO (ssao) was removed in 0.2.1; a saved one loads as Bloom, also from a 0.1.x effects line."""
        ini = os.path.join(self.t, "settings.ini")
        write(ini, "NFSU2_EFFECTS=ssao\nNFSU2_VOLUME=7\n")
        rc, out = bash('migrate_settings "%s"; migrate_settings "%s"' % (ini, ini), self.env)
        self.assertEqual((rc, read(ini)), (0, "NFSU2_EFFECTS=bloom\nNFSU2_VOLUME=7\n"))
        self.assertEqual(len([l for l in out if "is now Bloom" in l]), 1)
        write(ini, "effects=ssao\n")
        rc, out = bash('migrate_settings "%s"' % ini, self.env)
        self.assertEqual((rc, read(ini)), (0, "NFSU2_EFFECTS=bloom\n"))

    def test_no_file_is_not_an_error_and_is_not_created(self):
        ini = os.path.join(self.t, "none.ini")
        rc, _ = bash('migrate_settings "%s"' % ini, self.env)
        self.assertEqual(rc, 0)
        self.assertFalse(os.path.exists(ini))


class MigrateSaves(Base):
    SAVE = "UDATA/45410047/p1/p1.nfs"

    def test_copies_old_saves_and_keeps_the_original(self):
        write(os.path.join(self.env["PORT_DATA"], self.SAVE), "save")
        write(os.path.join(self.env["PORT_DATA"], "TDATA/a.bin"), "t")
        rc, out = bash("migrate_saves", self.env)
        self.assertEqual(rc, 0)
        self.assertEqual(read(os.path.join(self.env["PORT_SAVES"], "xboxrecomp", self.SAVE)), "save")
        self.assertEqual(read(os.path.join(self.env["PORT_SAVES"], "xboxrecomp", "TDATA/a.bin")), "t")
        self.assertEqual(read(os.path.join(self.env["PORT_DATA"], self.SAVE)), "save")
        self.assertEqual(len([l for l in out if l.startswith("LOG ")]), 2)
        self.assertFalse([l for l in out if l.startswith("CREATED")])   # saves are never announced
        self.assertFalse(os.path.exists(os.path.join(self.env["PORT_SAVES"], "xboxrecomp", "UDATA.part")))

    def test_never_replaces_saves_that_are_already_there(self):
        write(os.path.join(self.env["PORT_DATA"], self.SAVE), "old")
        write(os.path.join(self.env["PORT_SAVES"], "xboxrecomp", self.SAVE), "new")
        rc, _ = bash("migrate_saves", self.env)
        self.assertEqual(rc, 0)
        self.assertEqual(read(os.path.join(self.env["PORT_SAVES"], "xboxrecomp", self.SAVE)), "new")

    def test_nothing_to_copy_creates_nothing(self):
        rc, _ = bash("migrate_saves", self.env)
        self.assertEqual(rc, 0)
        self.assertFalse(os.path.exists(self.env["PORT_SAVES"]))


class SwapApp(Base):
    def test_first_install_puts_the_new_app_in_place_and_announces_it_first(self):
        write(os.path.join(self.env["PORT_WORK"], "app.new", "new.txt"), "n")
        os.makedirs(os.path.dirname(self.env["PORT_APP"]))   # the installer makes the app's folder
        rc, out = bash("swap_app", self.env)
        self.assertEqual(rc, 0)
        self.assertEqual(read(os.path.join(self.env["PORT_APP"], "new.txt")), "n")
        self.assertEqual(out, ["CREATED " + self.env["PORT_APP"]])

    def test_rebuild_replaces_the_old_app_and_leaves_no_old_copy(self):
        write(os.path.join(self.env["PORT_WORK"], "app.new", "new.txt"), "n")
        write(os.path.join(self.env["PORT_APP"], "old.txt"), "o")
        rc, _ = bash("swap_app", self.env)
        self.assertEqual(rc, 0)
        self.assertEqual(sorted(os.listdir(self.env["PORT_APP"])), ["new.txt"])
        self.assertFalse(os.path.exists(os.path.join(self.env["PORT_WORK"], "app.old")))

    def test_finish_without_a_new_app_keeps_the_old_one(self):
        write(os.path.join(self.env["PORT_APP"], "old.txt"), "o")
        os.makedirs(self.env["PORT_WORK"])
        rc, out = bash("step_finish", self.env)
        self.assertEqual(rc, 1)
        self.assertTrue(any(l.startswith("ERROR ") for l in out))
        self.assertTrue(os.path.exists(os.path.join(self.env["PORT_APP"], "old.txt")))


class SwapSafety(Base):
    def new_app(self):
        write(os.path.join(self.env["PORT_WORK"], "app.new", "new.txt"), "n")
        write(os.path.join(self.env["PORT_APP"], "old.txt"), "o")

    def test_a_stop_signal_during_the_swap_is_ignored_and_the_new_app_lands(self):
        self.new_app()
        code = 'mv() { command mv "$@"; [ "$1" = "$PORT_APP" ] && kill -TERM $$; return 0; }; swap_app'
        rc, out = bash(code, self.env)
        self.assertEqual(rc, 0)
        self.assertEqual(os.listdir(self.env["PORT_APP"]), ["new.txt"])
        self.assertEqual(out, ["CREATED " + self.env["PORT_APP"]])

    def test_a_failed_rename_puts_the_old_app_back_and_announces_nothing(self):
        write(os.path.join(self.env["PORT_APP"], "old.txt"), "o")
        os.makedirs(self.env["PORT_WORK"])                       # no app.new: the second move fails
        rc, out = bash("swap_app", self.env)
        self.assertEqual(rc, 1)
        self.assertEqual(os.listdir(self.env["PORT_APP"]), ["old.txt"])
        self.assertFalse([l for l in out if l.startswith("CREATED")])
        self.assertTrue(any(l.startswith("ERROR ") for l in out))

    def test_the_old_app_is_never_announced(self):
        self.new_app()
        _, out = bash("swap_app", self.env)
        self.assertFalse([l for l in out if "app.old" in l])


class StepApp(Base):
    def test_a_leftover_app_new_does_not_block_the_step(self):
        kit = os.path.join(self.t, "kit")
        write(os.path.join(kit, "VERSION"), "1.0\n")
        write(os.path.join(kit, "mac", "make_icon.sh"), "#!/bin/bash\nexit 0\n")
        write(os.path.join(kit, "mac", "assemble_app.sh"), '#!/bin/bash\ntouch "$4/built"\n')
        write(os.path.join(self.env["PORT_WORK"], "app.new", "stale.txt"), "s")
        env = dict(self.env, PORT_KIT=kit, PORT_DATA=self.env["PORT_DATA"])
        rc, out = bash("step_app", env)
        self.assertEqual(rc, 0, out)
        self.assertEqual(os.listdir(os.path.join(self.env["PORT_WORK"], "app.new")), ["built"])


class MigrateSavesMerge(Base):
    def test_a_missing_file_is_copied_next_to_one_that_is_already_there(self):
        write(os.path.join(self.env["PORT_DATA"], "UDATA/a/old.dat"), "old-a")
        write(os.path.join(self.env["PORT_DATA"], "UDATA/b/only.dat"), "only")
        write(os.path.join(self.env["PORT_SAVES"], "xboxrecomp/UDATA/a/old.dat"), "NEW-a")
        rc, _ = bash("migrate_saves", self.env)
        self.assertEqual(rc, 0)
        base = os.path.join(self.env["PORT_SAVES"], "xboxrecomp", "UDATA")
        self.assertEqual(read(os.path.join(base, "a/old.dat")), "NEW-a")      # never replaced
        self.assertEqual(read(os.path.join(base, "b/only.dat")), "only")      # merged in
        self.assertEqual(read(os.path.join(self.env["PORT_DATA"], "UDATA/a/old.dat")), "old-a")


class SettingsWriteFailure(Base):
    def test_a_failed_write_leaves_the_settings_as_they_were(self):
        ini = os.path.join(self.t, "settings.ini")
        write(ini, "gamma=modern\n")
        rc, out = bash('printf() { return 1; }; migrate_settings "%s"' % ini, self.env)
        self.assertEqual((rc, read(ini)), (0, "gamma=modern\n"))
        self.assertFalse(os.path.exists(ini + ".part"))


class FinishOrder(Base):
    def test_the_migrations_run_after_the_swap_and_cannot_cost_the_app(self):
        write(os.path.join(self.env["PORT_WORK"], "app.new", "new.txt"), "n")
        write(os.path.join(self.env["PORT_DATA"], "UDATA/a.dat"), "x")
        write(self.env["PORT_SAVES"], "not a folder")               # the saves copy cannot work
        os.makedirs(os.path.dirname(self.env["PORT_APP"]))
        rc, out = bash("step_finish", self.env)
        self.assertEqual(rc, 0, out)
        self.assertEqual(read(os.path.join(self.env["PORT_APP"], "new.txt")), "n")
        self.assertTrue(any(l.startswith("LOG Saves:") for l in out))
        self.assertLess([i for i, l in enumerate(out) if l.startswith("CREATED")][0],
                        [i for i, l in enumerate(out) if l.startswith("LOG Saves:")][0])


class DiscStepOnInstall(Base):
    def probe_says(self, answer):
        kit = os.path.join(self.t, "kit")
        write(os.path.join(kit, "bin", "probe"), "print(%r)\n" % answer)   # run as /usr/bin/python3 -IB probe
        os.chmod(os.path.join(kit, "bin", "probe"), 0o755)
        return dict(self.env, PORT_KIT=kit, PORT_MODE="install", PORT_SOURCE=os.path.join(self.t, "disc.iso"))

    def test_the_chosen_game_passes(self):
        rc, out = bash("step_disc", dict(self.probe_says('{"verdict": "ok", "game_id": "nfsu1"}'), PORT_GAME="nfsu1"))
        self.assertEqual((rc, out), (0, []))

    def test_another_game_on_the_disc_is_refused(self):
        rc, out = bash("step_disc", dict(self.probe_says('{"verdict": "ok", "game_id": "other"}'), PORT_GAME="nfsu1"))
        self.assertEqual(rc, 1)
        self.assertTrue(out[0].startswith("ERROR ") and "another game" in out[0])

    def test_no_game_named_by_the_installer_takes_the_probe_alone(self):
        env = self.probe_says('{"verdict": "ok", "game_id": ""}')
        env.pop("PORT_GAME", None)
        rc, _ = bash("unset PORT_GAME; step_disc", env)
        self.assertEqual(rc, 0)


class DiscStepOnRebuild(Base):
    def test_missing_program_is_a_plain_error(self):
        os.makedirs(self.env["PORT_DATA"])
        env = dict(self.env, PORT_KIT=os.path.join(self.t, "kit"))
        rc, out = bash("step_disc", env)
        self.assertEqual(rc, 1)
        self.assertTrue(out[0].startswith("ERROR ") and "Reinstall" in out[0])


class GameRunning(Base):
    """The settings and saves move only while the game is not running (it writes them on quit): the install refuses
    at its start and before the swap, and waits (Stop still works) at the end of the app step."""

    def setUp(self):
        super().setUp()
        self.procs = []
        self.addCleanup(self.stop_all)

    def stop_all(self):
        for p in self.procs:
            if p.poll() is None:
                p.kill()
                p.wait()

    def start_game(self, seconds=30):
        """A process run from inside the installed app, as the game is."""
        exe = os.path.join(self.env["PORT_APP"], "Contents", "MacOS", "game")
        if not os.path.exists(exe):                # a small program of our own (a copied system one is not run)
            os.makedirs(os.path.dirname(exe), exist_ok=True)
            src = os.path.join(self.t, "game.c")
            write(src, "#include <stdlib.h>\n#include <unistd.h>\nint main(int c, char **v) { sleep(atoi(v[1])); return 0; }\n")
            subprocess.run(["/usr/bin/clang", "-o", exe, src], check=True)
        p = subprocess.Popen([exe, str(seconds)])
        self.procs.append(p)
        return p

    def test_game_running_sees_only_this_app(self):
        self.assertEqual(bash("game_running", self.env)[0], 1)
        p = self.start_game()
        self.assertEqual(bash("game_running", self.env)[0], 0)
        other = dict(self.env, PORT_APP=os.path.join(self.t, "apps", "NFS Underground 2.app"))
        self.assertEqual(bash("game_running", other)[0], 1)    # another app whose name starts the same
        p.kill(); p.wait()
        self.assertEqual(bash("game_running", self.env)[0], 1)

    def test_the_disc_step_refuses_while_the_game_runs(self):
        self.start_game()
        for mode in ("rebuild", "install"):
            rc, out = bash("step_disc", dict(self.env, PORT_MODE=mode))
            self.assertEqual(rc, 1)
            self.assertTrue(out[0].startswith("ERROR ") and "Quit NFS Underground" in out[0], out)

    def test_finish_refuses_before_the_swap_and_moves_nothing(self):
        write(os.path.join(self.env["PORT_WORK"], "app.new", "new.txt"), "n")
        write(os.path.join(self.env["PORT_DATA"], "UDATA", "s.sav"), "s")
        self.start_game()
        rc, out = bash("step_finish", self.env)
        self.assertEqual(rc, 1)
        self.assertTrue(any(l.startswith("ERROR ") and "Quit NFS Underground" in l for l in out), out)
        self.assertFalse([l for l in out if l.startswith("CREATED")])
        self.assertTrue(os.path.exists(os.path.join(self.env["PORT_APP"], "Contents", "MacOS", "game")))   # the old app
        self.assertTrue(os.path.exists(os.path.join(self.env["PORT_DATA"], "UDATA", "s.sav")))            # not moved
        self.assertTrue(os.path.exists(os.path.join(self.env["PORT_WORK"], "app.new", "new.txt")))

    def test_the_wait_ends_when_the_game_quits(self):
        self.start_game(2)
        rc, out = bash("wait_for_game", dict(self.env, PORT_GAME_WAIT="20"))
        self.assertEqual(rc, 0, out)
        self.assertTrue(out and out[0].startswith("PROGRESS ") and "Quit NFS Underground" in out[0], out)

    def test_the_wait_gives_up_with_a_plain_error(self):
        self.start_game()
        rc, out = bash("wait_for_game", dict(self.env, PORT_GAME_WAIT="2"))
        self.assertEqual(rc, 1)
        self.assertTrue(out[-1].startswith("ERROR ") and "Quit NFS Underground" in out[-1], out)

    def test_no_game_no_wait(self):
        self.assertEqual(bash("wait_for_game", self.env), (0, []))


class FinishIsWhole(Base):
    """Finish is the commit: a Stop signal anywhere in it is ignored (the app does not send one there, but one sent
    just before can arrive), so it never ends between the swap and the settings move."""

    def test_a_stop_signal_at_the_start_of_finish_is_ignored(self):
        write(os.path.join(self.env["PORT_WORK"], "app.new", "new.txt"), "n")
        write(os.path.join(self.env["PORT_APP"], "old.txt"), "o")
        code = 'find() { kill -TERM $$; command find "$@"; }; migrate_saves() { echo "LOG moved"; }; migrate_settings() { :; }; step_finish'
        rc, out = bash(code, self.env)
        self.assertEqual(rc, 0, out)
        self.assertEqual(os.listdir(self.env["PORT_APP"]), ["new.txt"])
        self.assertEqual(out, ["CREATED " + self.env["PORT_APP"], "LOG moved"])

    def test_a_stop_signal_after_finish_is_ignored_to_the_end(self):
        """Finish is the last step: a Stop signal that arrives after it (one sent just before it began) must not end
        the script between the swap and its DONE line."""
        write(os.path.join(self.env["PORT_WORK"], "app.new", "new.txt"), "n")
        os.makedirs(os.path.dirname(self.env["PORT_APP"]))   # the installer makes the app's folder
        code = 'migrate_saves() { :; }; migrate_settings() { :; }; run_step finish; kill -TERM $$; echo "still here"'
        rc, out = bash(code, self.env)
        self.assertEqual(rc, 0, out)
        self.assertEqual(out[-2:], ["DONE finish", "still here"])

    def test_a_stop_signal_right_after_the_swap_is_ignored(self):
        write(os.path.join(self.env["PORT_WORK"], "app.new", "new.txt"), "n")
        write(os.path.join(self.env["PORT_APP"], "old.txt"), "o")
        code = 'migrate_saves() { kill -TERM $$; echo "LOG moved"; }; migrate_settings() { :; }; step_finish'
        rc, out = bash(code, self.env)
        self.assertEqual(rc, 0, out)
        self.assertEqual(out[-1], "LOG moved")


if __name__ == "__main__":
    unittest.main()
