#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
# NFS Underground's upgrade from 0.1.x and 0.2.x, run by the shared install script after the app swap
# (installer/install_steps.sh migrate_old_layout):
#   bash migrate.sh <version of the app it replaced>     PORT_DATA, PORT_SAVES, PLAYER_ROOT set
# 0.1.x kept the game's saves in <data>/UDATA and TDATA; the game reads <saves>/xboxrecomp/UDATA and TDATA. Copied, never
# moved, file by file: a file already in the new place is never replaced. settings.ini gets the settings menu's key names
# (migrate_settings.py). Prints LOG lines; exit 1 when something is left to do (the next install or rebuild tries again).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
failed=0

for name in UDATA TDATA; do
  from="${PORT_DATA:?}/$name"; to="${PORT_SAVES:?}/xboxrecomp/$name"
  [ -d "$from" ] || continue
  copied=0; skipped=0
  list="$(mktemp)" || { echo "LOG Saves: $from could not be listed."; failed=1; continue; }
  find "$from" -type f -print0 > "$list" || { echo "LOG Saves: $from could not be read whole; its files stay there."; failed=1; }
  while IFS= read -r -d '' file; do
    rel="${file#"$from"/}"
    if [ -e "$to/$rel" ]; then skipped=$((skipped + 1)); continue; fi
    if mkdir -p "$(dirname "$to/$rel")" && cp -p "$file" "$to/$rel.part" && mv "$to/$rel.part" "$to/$rel"; then
      copied=$((copied + 1))
    else
      rm -f "${to:?}/${rel:?}.part"
      echo "LOG Saves: $file could not be copied to $to/$rel; the old copy is kept."
      failed=1
    fi
  done < "$list"
  rm -f "${list:?}"
  echo "LOG Saves: $name: $copied copied to $PORT_SAVES/xboxrecomp, $skipped already there and left as they are (the old files are kept)."
done
root="${PLAYER_ROOT:-}"
[ -n "$root" ] || { echo "LOG The player folder is unknown; the earlier settings were not looked at."; exit 1; }
[ ! -d "$root/player" ] || /usr/bin/python3 -IB "$HERE/migrate_settings.py" "$root/player" || failed=1   # it logs why
exit "$failed"
