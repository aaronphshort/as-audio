#!/bin/bash
# AS.AUDIO Same Diff  |  Installer builder  (double-click "Make Installer.command", or: bash make_pkg.sh)
#
# Wraps dist/Same Diff.app into a .pkg that installs to /Applications.
# Signing: uses a "Developer ID Installer" certificate if one is in your keychain (and
# notarizes if NOTARY_PROFILE is set); otherwise the .pkg is unsigned and friends use
# System Settings › Privacy & Security › "Open Anyway" once.

set -euo pipefail
cd "$(dirname "$0")"

APP="Same Diff"
BUNDLE_ID="audio.as.samediff"
VERSION="$(grep '^VERSION=' build.sh | head -1 | cut -d'"' -f2)"
APP_PATH="dist/${APP}.app"

echo ""
echo "📦  AS.AUDIO ${APP} v${VERSION} — Installer Builder"
echo "────────────────────────────────────"

if [[ ! -d "$APP_PATH" ]]; then
  echo "✗ ${APP_PATH} not found. Double-click \"Build App.command\" first."
  exit 1
fi
BUILT="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$APP_PATH/Contents/Info.plist" 2>/dev/null || echo '?')"
if [[ "$BUILT" != "$VERSION" ]]; then
  echo "✗ dist app is v${BUILT} but this folder is v${VERSION}. Run \"Build App.command\" again first."
  exit 1
fi

ARCHS="$(lipo -archs "${APP_PATH}/Contents/MacOS/${APP}")"
HOSTS="$(echo "$ARCHS" | tr ' ' ',')"
echo "→ App architecture: ${ARCHS}"
if [[ "$ARCHS" == "x86_64" ]]; then
  echo "  (Apple Silicon Macs will be offered Rosetta during install if they don't have it.)"
fi

if ! codesign --verify --deep --strict "$APP_PATH" 2>/dev/null; then
  echo "→ App signature missing or broken — re-signing ad-hoc..."
  codesign --force --deep -s - "$APP_PATH"
fi

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/root/Applications" "$WORK/res"
ditto "$APP_PATH" "$WORK/root/Applications/${APP}.app"

echo "→ Building component package..."
pkgbuild --analyze --root "$WORK/root" "$WORK/component.plist" >/dev/null
# always install to /Applications (don't "upgrade" a stray copy somewhere else)
plutil -replace 0.BundleIsRelocatable -bool NO "$WORK/component.plist"
pkgbuild --root "$WORK/root" --component-plist "$WORK/component.plist" \
  --identifier "${BUNDLE_ID}.pkg" --version "$VERSION" --install-location / \
  "$WORK/component.pkg" >/dev/null

cat > "$WORK/res/welcome.html" <<HTML
<html><head><meta charset="utf-8"></head><body style="font-family:-apple-system,Helvetica;font-size:13px;line-height:1.5">
<h2 style="font-weight:600">${APP} ${VERSION}</h2>
<p><i>"Did the mastering engineer really do anything?"</i></p>
<p>Compares a reference mix against one or two masters: loudness, peaks, dynamics, tone,
stereo width, timing and encode checks, with a level-matched A/B player.</p>
<p>${APP} will be installed in your Applications folder.</p>
<p style="color:#666">AS.AUDIO</p>
</body></html>
HTML
cat > "$WORK/res/conclusion.html" <<HTML
<html><head><meta charset="utf-8"></head><body style="font-family:-apple-system,Helvetica;font-size:13px;line-height:1.5">
<h2 style="font-weight:600">Installed</h2>
<p>Open <b>${APP}</b> from your Applications folder.</p>
<p>If macOS says it can't be opened: go to <b>System Settings › Privacy &amp; Security</b>,
scroll down, and click <b>Open Anyway</b> next to ${APP}. You only need to do this once.</p>
</body></html>
HTML

cat > "$WORK/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
  <title>${APP} ${VERSION}</title>
  <organization>audio.as</organization>
  <welcome file="welcome.html" mime-type="text/html"/>
  <conclusion file="conclusion.html" mime-type="text/html"/>
  <options customize="never" require-scripts="false" hostArchitectures="${HOSTS}"/>
  <domains enable_localSystem="true"/>
  <choices-outline>
    <line choice="default"><line choice="${BUNDLE_ID}.pkg"/></line>
  </choices-outline>
  <choice id="default"/>
  <choice id="${BUNDLE_ID}.pkg" visible="false"><pkg-ref id="${BUNDLE_ID}.pkg"/></choice>
  <pkg-ref id="${BUNDLE_ID}.pkg" version="${VERSION}" onConclusion="none">component.pkg</pkg-ref>
</installer-gui-script>
XML

mkdir -p installer
# Label the file by chip ("Apple Silicon" / "Intel") so the two builds are easy to tell apart.
# Set PKG_LABEL=none for an unlabeled name.
case "${PKG_LABEL:-auto}" in
  auto) if [[ "$ARCHS" == "arm64" ]]; then LABEL="Apple Silicon"; else LABEL="Intel"; fi ;;
  none) LABEL="" ;;
  *)    LABEL="$PKG_LABEL" ;;
esac
OUT="installer/${APP// /-}-${VERSION}${LABEL:+-${LABEL// /-}}.pkg"
if [[ -e "$OUT" ]]; then OUT="${OUT%.pkg}-$(date +%Y%m%d-%H%M%S).pkg"; fi

DEV_ID_INSTALLER="${DEV_ID_INSTALLER:-$(security find-identity -v 2>/dev/null | grep -o '"Developer ID Installer: [^"]*"' | head -1 | tr -d '"' || true)}"
echo "→ Building installer..."
if [[ -n "$DEV_ID_INSTALLER" ]]; then
  echo "  Signing with: ${DEV_ID_INSTALLER}"
  productbuild --distribution "$WORK/distribution.xml" --resources "$WORK/res" \
    --package-path "$WORK" --sign "$DEV_ID_INSTALLER" --timestamp "$OUT" >/dev/null
  if [[ -n "${NOTARY_PROFILE:-}" ]]; then
    echo "→ Notarizing (keychain profile: ${NOTARY_PROFILE})..."
    xcrun notarytool submit "$OUT" --keychain-profile "$NOTARY_PROFILE" --wait
    xcrun stapler staple "$OUT"
  fi
else
  echo "  No Developer ID Installer certificate — the .pkg is unsigned (friends use \"Open Anyway\" once)."
  productbuild --distribution "$WORK/distribution.xml" --resources "$WORK/res" \
    --package-path "$WORK" "$OUT" >/dev/null
fi

GUIDE="installer/How to install ${APP}.txt"
cat > "$GUIDE" <<TXT
${APP} ${VERSION} - how to install
=================================

There are two installers. Pick the one for your Mac
(Apple menu > About This Mac > "Chip" or "Processor"):
  - Apple M1/M2/M3/M4...   -> "${APP// /-}-${VERSION}-Apple-Silicon.pkg"
  - Intel                -> "${APP// /-}-${VERSION}-Intel.pkg"
(The Intel one also runs on Apple Silicon through Rosetta, but slower.)

1. Double-click the installer for your Mac.

2. If macOS says it "can't be opened" / "Apple could not verify" it:
     - Click Done (not Move to Trash).
     - Open System Settings > Privacy & Security.
     - Scroll down to the Security section. Next to the message about
       the installer, click "Open Anyway", then enter your password.
   (On macOS 14 and earlier you can also right-click the .pkg > Open > Open.)

3. Follow the installer. (If you used the Intel installer on an Apple Silicon
   Mac, you may be asked to install Rosetta first. It's Apple's, only needed once.)

4. Open ${APP} from your Applications folder. If it's blocked the first time,
   use the same "Open Anyway" button in Privacy & Security.

Made by AS.AUDIO. This app isn't from the App Store, so macOS asks you to
confirm it once. Nothing is sent anywhere: all analysis happens on your Mac.
TXT

echo ""
echo "✓ Done! Send these to your friends:"
echo "  ${OUT}"
echo "  ${GUIDE}"
echo ""
open -R "$OUT" 2>/dev/null || true
