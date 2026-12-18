#!/bin/bash
# AS.AUDIO Same Diff — one double-click: build the app, build the installer,
# install it to /Applications (asks for your Mac password) and open it.
cd "$(dirname "$0")" || exit 1
set -e
bash build.sh
bash make_pkg.sh
PKG="$(ls -t installer/*.pkg | head -1)"
echo ""
echo "→ Installing ${PKG} (enter your Mac password if asked)..."
sudo installer -pkg "$PKG" -target /
echo "→ Opening Same Diff..."
open "/Applications/Same Diff.app"
echo ""
echo "✓ Done. You can close this window."
read -n 1 -s -r -p "Press any key to close..."
