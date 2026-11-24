#!/bin/bash
# AS.AUDIO Same Diff  |  Build script  (double-click "Build App.command", or: bash build.sh)
#
# Builds dist/Same Diff.app for this Mac's chip, inside its own virtual environment.
# Signing: uses a "Developer ID Application" certificate if one is in your keychain,
# otherwise signs ad-hoc (the most that's possible without an Apple Developer account).

set -euo pipefail
cd "$(dirname "$0")"

APP="Same Diff"
VERSION="0.9.4"
BUNDLE_ID="audio.as.samediff"
PY="${PYTHON:-python3}"

echo ""
echo "🎛  AS.AUDIO ${APP} v${VERSION} — App Builder"
echo "────────────────────────────────────"

if ! command -v "$PY" >/dev/null 2>&1; then
  echo "✗ python3 not found. Install Python from https://www.python.org/downloads/macos/ and run this again."
  exit 1
fi

ARCH="$(uname -m)"
PYPATH="$("$PY" -c 'import sys; print(sys.executable)')"
PYVER="$("$PY" -c 'import sys; print(".".join(map(str, sys.version_info[:3])))')"
MINOS="$("$PY" -c 'import sysconfig; print(sysconfig.get_config_var("MACOSX_DEPLOYMENT_TARGET") or "")')"
echo "→ Python ${PYVER}  (${PYPATH})"
echo "→ Building for: ${ARCH}"
if [[ "$ARCH" == "x86_64" ]]; then
  echo "  Intel build: runs natively on Intel Macs, and on Apple Silicon through Rosetta."
else
  echo "  Apple Silicon build: runs natively on Apple Silicon Macs only."
fi
case "$PYPATH" in
  */homebrew/*|/usr/local/Cellar/*|/usr/local/opt/*)
    echo ""
    echo "  ⚠ This is Homebrew Python. Apps built with it usually only open on this macOS"
    echo "    version or newer. For an app you'll share, the python.org installer is safer:"
    echo "    https://www.python.org/downloads/macos/  (then run: PYTHON=python3.12 bash build.sh)"
    echo "" ;;
esac
[[ -n "$MINOS" ]] && echo "→ Friends will need macOS ${MINOS} or newer (set by this Python build)"

VENV=".build-venv-${ARCH}"
if [[ ! -d "$VENV" ]]; then
  echo "→ Creating build environment (${VENV})..."
  "$PY" -m venv "$VENV"
fi
echo "→ Installing dependencies..."
"$VENV/bin/python" -m pip install -q --upgrade pip
"$VENV/bin/python" -m pip install -q -r requirements.txt

echo "→ Checking icon..."
[[ -f "icon/SameDiff.icns" ]] || { echo "✗ icon/SameDiff.icns is missing"; exit 1; }

echo "→ Cleaning previous build..."
rm -rf build dist "${APP}.spec"

echo "→ Building .app (a few minutes — scipy is big)..."
"$VENV/bin/python" -m PyInstaller \
  --windowed \
  --name "${APP}" \
  --icon "icon/SameDiff.icns" \
  --add-data "same-diff.html:." \
  --collect-all _soundfile_data \
  --collect-submodules scipy.signal \
  --osx-bundle-identifier "${BUNDLE_ID}" \
  --noconfirm \
  server.py

APP_PATH="dist/${APP}.app"
PLIST="${APP_PATH}/Contents/Info.plist"
echo "→ Stamping version ${VERSION}..."
pb() { /usr/libexec/PlistBuddy -c "Set :$1 $3" "$PLIST" 2>/dev/null || /usr/libexec/PlistBuddy -c "Add :$1 $2 $3" "$PLIST"; }
pb CFBundleShortVersionString string "${VERSION}"
pb CFBundleVersion string "${VERSION}"
pb CFBundleDisplayName string "${APP}"
pb LSApplicationCategoryType string "public.app-category.music"
pb NSHumanReadableCopyright string "AS.AUDIO"
[[ -n "$MINOS" ]] && pb LSMinimumSystemVersion string "${MINOS}"

echo "→ Signing..."
DEV_ID_APP="${DEV_ID_APP:-$(security find-identity -v -p codesigning 2>/dev/null | grep -o '"Developer ID Application: [^"]*"' | head -1 | tr -d '"' || true)}"
if [[ -n "$DEV_ID_APP" ]]; then
  echo "  Developer ID: ${DEV_ID_APP}"
  codesign --force --deep --options runtime --timestamp \
    --entitlements entitlements.plist -s "$DEV_ID_APP" "$APP_PATH"
else
  echo "  No Developer ID certificate found — signing ad-hoc."
  codesign --force --deep -s - "$APP_PATH"
fi
codesign --verify --deep --strict "$APP_PATH" && echo "  ✓ Signature verified"

echo ""
echo "✓ Done! ${APP} v${VERSION} ($(lipo -archs "${APP_PATH}/Contents/MacOS/${APP}")) is at:"
echo "  ${APP_PATH}"
echo ""
echo "Next: double-click \"Make Installer.command\" to build the .pkg for friends."
echo ""
