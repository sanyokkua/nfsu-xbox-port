#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
# NFS Underground's step before the app swap (installer/install_steps.sh mark_migration):
#   bash before_swap.sh <marked version>     PLAYER_ROOT set
# Copies player/settings.ini to player/settings.ini.old (unless an earlier run's copy is there): the new app does not know
# the old keys and drops them when it saves, so a settings move that failed is retried from the copy. Exit 1 when the copy
# cannot be made: the install stops before the swap.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
root="${PLAYER_ROOT:-}"
[ -n "$root" ] && [ -d "$root/player" ] || exit 0
exec /usr/bin/python3 -IB "$HERE/migrate_settings.py" --snapshot "$root/player"
