#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 sanyokkua and contributors
# Puts the game's .app together from the built program: SDL2 (sdl2-compat) and SDL3 in Frameworks, the icon in
# Resources, ad hoc signed.
#
#   assemble_app.sh <binary> <libs dir> <icon .icns, or - for none> <app path> <version>
#
# <libs dir> holds libSDL2-2.0.0.dylib and libSDL3.0.dylib. It writes only inside <app path> (made if missing) and
# refuses a folder that already holds an app. Moving the app into place is the caller's job (install_steps.sh).
set -euo pipefail

[ $# -eq 5 ] || { echo "usage: $0 <binary> <libs dir> <icon.icns|-> <app path> <version>" >&2; exit 2; }
BIN="$1" LIBS="$2" ICON="$3" APP="$4" VERSION="$5"
[ ! -e "$APP/Contents" ] || { echo "$APP already holds an app" >&2; exit 1; }

mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Frameworks" "$APP/Contents/Resources"
cp "$BIN" "$APP/Contents/MacOS/nfsu1"
cp "$LIBS/libSDL2-2.0.0.dylib" "$APP/Contents/Frameworks/"
cp "$LIBS/libSDL3.0.dylib" "$APP/Contents/Frameworks/libSDL3.dylib"   # sdl2-compat loads @loader_path/libSDL3.dylib
[ "$ICON" = - ] || cp "$ICON" "$APP/Contents/Resources/nfsu1.icns"

cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>NFS Underground</string>
  <key>CFBundleDisplayName</key><string>NFS Underground</string>
  <key>CFBundleIdentifier</key><string>io.github.sanyokkua.nfsu1</string>
  <key>CFBundleExecutable</key><string>nfsu1</string>
  <key>CFBundleIconFile</key><string>nfsu1</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>$VERSION</string>
  <key>CFBundleVersion</key><string>$VERSION</string>
  <key>LSMinimumSystemVersion</key><string>15.0</string>
  <key>LSApplicationCategoryType</key><string>public.app-category.racing-games</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>GCSupportsControllerUserInteraction</key><true/>
</dict></plist>
PLIST

codesign --force --sign - "$APP"/Contents/Frameworks/*.dylib >/dev/null 2>&1
codesign --force --sign - "$APP" >/dev/null 2>&1
