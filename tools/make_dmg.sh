#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
# The players' DMG: "NFS Underground Installer.app" (the porting kit's SwiftUI installer) with its kit: the lifter, the
# engine's runtime and Apple host as compiled objects, our scripts, SDL for macOS 15+. No game code and no game data: the
# installer builds the game on the player's Mac from their own disc image. tests/dmg_no_game_code.sh checks the result.
#   tools/make_dmg.sh            -> build/dmg/NFS-Underground-<version>.dmg (+ .sha256)
# Needs: build/deps (tools/build_deps.sh) and the release build (tools/build_release.sh).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; cd "$ROOT"
export PATH="/opt/homebrew/bin:$PATH"
VERSION="$(cat VERSION)"
NAME="NFS Underground"
OUT=build/dmg; STAGE="$OUT/stage"; KIT="$OUT/kit"; APP="$STAGE/$NAME Installer.app"
DMG="$OUT/NFS-Underground-$VERSION.dmg"
[ -z "$(git status --porcelain -- engine mac installer tools VERSION CHANGELOG.md)" ] ||
  { echo "uncommitted changes in the kit's sources (engine, mac, installer, tools): commit them first"; exit 1; }
[ -f build/deps/lib/libSDL3.0.dylib ] || { echo "run tools/build_deps.sh first"; exit 1; }
IVER="$(/usr/bin/python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1]))["version"])' installer/installer.json)"
[ "$IVER" = "$VERSION" ] || { echo "installer/installer.json says version $IVER, VERSION says $VERSION: make them the same"; exit 1; }
cmake --build build/release >/dev/null

rm -rf "$OUT" && mkdir -p "$STAGE" "$KIT/bin" "$KIT/mac/icon" "$KIT/libs" "$KIT/licenses"

# the kit: lifter, runtime objects, link line (tools/kit.py)
/usr/bin/python3 -I tools/kit.py build/release "$KIT"
# what the installer app runs: the probe and the install steps (installer.json names them under kit/bin/)
cp installer/probe.py "$KIT/bin/probe"
cp installer/install_steps.sh "$KIT/bin/install_steps.sh"
chmod 755 "$KIT/bin/probe" "$KIT/bin/install_steps.sh"
# the scripts they call
cp mac/xdvdfs.py mac/xbe_check.py mac/copy_disc.py mac/build_game.sh mac/assemble_app.sh mac/make_icon.sh "$KIT/mac/"
cp mac/icon/xbe_title_image.py mac/icon/squircle.swift "$KIT/mac/icon/"
swiftc -O -o "$KIT/mac/icon/squircle" mac/icon/squircle.swift -target arm64-apple-macos15.0 2>/dev/null ||
  echo "note: no swiftc here, so the icon shape is compiled on the player's Mac"
cp build/deps/lib/libSDL2-2.0.0.dylib build/deps/lib/libSDL3.0.dylib "$KIT/libs/"
echo "$VERSION" > "$KIT/VERSION"
# licences and notices
cp -R LICENSES/. "$KIT/licenses/"
cp -R build/deps/share/licenses/. "$KIT/licenses/"
cp LICENSE NOTICE THIRD_PARTY_NOTICES.md "$KIT/"
echo "$NAME for Mac $VERSION ($(git rev-parse --short HEAD)): the source of everything in this kit is https://github.com/sanyokkua/nfsu-xbox-port/tree/v$VERSION plus the upstream projects listed in NOTICE." > "$KIT/SOURCE.txt"

# the installer app: built here with the Command Line Tools' Swift, signed ad hoc. The script changes into installer/,
# so every path is given absolute.
installer/build_installer.sh "$ROOT/$STAGE" --config "$ROOT/installer/installer.json" --changelog "$ROOT/CHANGELOG.md" \
  --kit "$ROOT/$KIT"
[ -d "$APP" ] || { echo "the installer app was not built: $APP"; exit 1; }
# the build's debug symbols name this Mac's folders: drop them, then sign again
strip -S "$APP/Contents/MacOS/InstallerApp" 2>/dev/null
codesign --force --sign - "$APP" >/dev/null 2>&1 && codesign -v "$APP"

# the DMG's other files
cp docs/dmg/read-me-first.txt "$STAGE/Read me first.txt"
cp THIRD_PARTY_NOTICES.md "$STAGE/Third-party notices.md"
ln -s /Applications "$STAGE/Applications"
hdiutil create -quiet -volname "$NAME" -srcfolder "$STAGE" -fs HFS+ -format UDZO "$DMG"
(cd "$OUT" && shasum -a 256 "$(basename "$DMG")" > "$(basename "$DMG").sha256")
tests/dmg_no_game_code.sh "$DMG"
echo "dmg: $DMG ($(du -h "$DMG" | cut -f1))"
