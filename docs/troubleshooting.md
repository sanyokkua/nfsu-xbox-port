# Troubleshooting

## Installing

| Problem | What to do |
|---|---|
| macOS says the installer cannot be opened | Allow it once: see [macOS blocks the installer](#macos-blocks-the-installer) |
| macOS says the file is damaged | Delete it and download it again from [Releases](https://github.com/sanyokkua/nfsu-xbox-port/releases/latest) |
| Command Line Tools are missing | Open Terminal, type `xcode-select --install`, wait until it finishes, press **Try again** in the installer |
| The installer refuses your disc image | It must be the USA Xbox disc, as `.iso`, `.xiso`, `.bin`, `.cue`, or a folder copied from the disc: see "Supported discs" in the [game notes](games/nfsu.md#supported-discs) |
| Not enough disk space | The installer needs 2.5 GB. Part of it is needed only while installing |
| The installer says the game is running | Quit **NFS Underground** first, then try again |
| The installation stops with an error | Try once more. If it stops again, report it with the installer's log (below) |

### macOS blocks the installer

The installer is not checked by Apple, so macOS blocks it the first time. Do this only with a file from this project's
[Releases](https://github.com/sanyokkua/nfsu-xbox-port/releases/latest) page. The picture is an example: your installer has another name.

1. Open the installer once and close the message with **Done**.
2. Open **System Settings > Privacy & Security** and scroll down to **Security**. Click **Open Anyway** next to the installer's name.

   <img src="screenshots/macos/1-privacy-and-security.webp" width="480" alt="The Security section of Privacy & Security, with Open Anyway next to the blocked installer">

3. macOS asks once more. Click **Open Anyway**.

   <img src="screenshots/macos/2-open-anyway.webp" width="260" alt="macOS asks whether to open the installer, with the buttons Open Anyway and Done">

4. Confirm with Touch ID or your Mac password. The installer opens, and macOS does not ask for this copy again.

   <img src="screenshots/macos/3-touch-id-or-password.webp" width="260" alt="macOS asks for Touch ID or an administrator's password">

You do not need to change **Allow applications from**.

## Playing

| Problem | What to do |
|---|---|
| The game runs slowly | Lower **Resolution Scale** in the settings menu |
| The controller does nothing | Check it in the settings menu: **Controls > Test controller and keys** |
| The settings menu does not open with F1 | On a MacBook press **fn+F1**, or use **Cmd+,** |
| A setting made things worse | **Other > All settings > Reset to default** |
| The first start after an update takes longer | This can happen: the graphics are prepared again |

## Known issues

| What you see | When | What to do |
|---|---|---|
| The picture is choppy, or the game runs slow | Resolution Scale 8x; lower steps with 60 fps | Choose a lower scale; with 60 fps start with 2x |
| Races come out a little different | **Frame Rate** is 60 | Set it to 30 for the Xbox's own behaviour |
| The settings menu does not pause the game | Before the green light, after the finish and in the game's menus; also at the end of a drag race with a blown engine | Before the green light: pause with Start (or P) first. At the end of the drag race the game ignores that too |
| Buildings and cars still change shape far away | As on the Xbox | Raise **Detail Distance** |
| Black bars | The picture and the display have different shapes: a MacBook's taller display, a display wider than 16:9, or **Aspect Ratio** 4:3 | **Aspect Ratio > Screen** follows your main display, from 4:3 to 16:9 |
| The best step of **Resolution Scale** is not right | **Aspect Ratio** is Screen and the game is on a second display | Choose the step yourself |
| A flat yellow rectangle on a loading screen | Seen once | Cause unknown |

**Not tested:** other Macs than an M1 Pro; external displays; displays wider than 16:9; split screen and replays; Career to the end;
controllers other than a PlayStation 4 one, two controllers at once and unplugging one during play; a whole race on the keyboard.

## Logs and reports

1. Write down what you did, what you expected and what happened.
2. Open the logs: settings menu, **Other > Logs**. If the game does not start, open the `logs` folder in Finder
   ([where it is](player-guide.md#files-and-folders)). If an installation failed, click **Show log** in the installer. The game's last log is `nfsu1.log`; `nfsu1.log.1` to `.5` are the ones before it. The installer writes a file named
   `install-` with the date.
3. Open an [issue](https://github.com/sanyokkua/nfsu-xbox-port/issues) with the game, the port's version, your Mac, the macOS
   version, a screenshot and the log.

Read the log before you attach it: it can contain folder names of your Mac. Never attach game files.
