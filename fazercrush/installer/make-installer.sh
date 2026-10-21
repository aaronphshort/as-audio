#!/bin/bash
# Fazercrush — build a macOS installer (.pkg) from an existing Release build.
#
#   ./installer/make-installer.sh
#
# Run it from the project folder after `cmake --build build`. It:
#   1. checks the AU and VST3 are universal (Apple Silicon + Intel),
#   2. signs them (ad-hoc by default, or with a Developer ID — see below),
#   3. packages them into dist/Fazercrush <version>.pkg with an AU / VST3
#      choice screen, installing to /Library/Audio/Plug-Ins,
#   4. adds a post-install step that clears the download quarantine flag on the installed
#      plug-ins, re-applies an ad-hoc signature if needed and refreshes the AU cache.
#
# Optional, if you join the Apple Developer Program (removes every Gatekeeper warning):
#   DEV_ID_APP="Developer ID Application: Your Name (TEAMID)" \
#   DEV_ID_INSTALLER="Developer ID Installer: Your Name (TEAMID)" \
#   NOTARY_PROFILE="fazercrush-notary" \
#   ./installer/make-installer.sh
# (create the notary profile once with: xcrun notarytool store-credentials fazercrush-notary)

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
ART="$ROOT/build/Fazercrush_artefacts/Release"
DIST="$ROOT/dist"
WORK="$ROOT/build/installer-work"

VERSION="$(sed -nE 's/^project\(Fazercrush VERSION ([0-9]+\.[0-9]+\.[0-9]+)\).*/\1/p' "$ROOT/CMakeLists.txt")"
[ -n "$VERSION" ] || { echo "Could not read the version from CMakeLists.txt"; exit 1; }

AU="$ART/AU/Fazercrush.component"
VST3="$ART/VST3/Fazercrush.vst3"

say() { printf '\n== %s\n' "$*"; }

# ---------------------------------------------------------------- 1. check the build
say "Fazercrush $VERSION installer"
for b in "$AU" "$VST3"; do
    [ -d "$b" ] || { echo "Missing $b — run the build first (cmake --build build)."; exit 1; }
done

check_universal() {   # bundle, executable name
    local exe="$1/Contents/MacOS/$2"
    local archs; archs="$(lipo -archs "$exe")"
    case "$archs" in
        *arm64*x86_64*|*x86_64*arm64*) echo "  $(basename "$1"): $archs" ;;
        *) echo "  $(basename "$1") is not universal ($archs) — it would not run on every Mac."
           echo "  Build from a fresh folder (the usual unzip command) so CMake picks up arm64;x86_64."; exit 1 ;;
    esac
    # Oldest macOS each slice will run on (should be 11.0).
    local a m
    for a in arm64 x86_64; do
        m="$(otool -arch "$a" -l "$exe" | awk '/LC_BUILD_VERSION/{f=1} f&&/minos/{print $2; exit}')"
        case "$m" in ""|11.0|11.0.0) ;; *) echo "  $(basename "$1") $a needs macOS $m (expected 11.0)"; exit 1 ;; esac
    done
}
say "Architectures"
check_universal "$AU"   Fazercrush
check_universal "$VST3" Fazercrush

# ---------------------------------------------------------------- 2. stage + sign
rm -rf "$WORK"; mkdir -p "$WORK" "$DIST"
mkdir -p "$WORK/root-au/Library/Audio/Plug-Ins/Components" \
         "$WORK/root-vst3/Library/Audio/Plug-Ins/VST3"
ditto "$AU"   "$WORK/root-au/Library/Audio/Plug-Ins/Components/Fazercrush.component"
ditto "$VST3" "$WORK/root-vst3/Library/Audio/Plug-Ins/VST3/Fazercrush.vst3"

STAGED=( "$WORK/root-au/Library/Audio/Plug-Ins/Components/Fazercrush.component"
         "$WORK/root-vst3/Library/Audio/Plug-Ins/VST3/Fazercrush.vst3" )

say "Signing"
for b in "${STAGED[@]}"; do
    xattr -cr "$b"
    if [ -n "${DEV_ID_APP:-}" ]; then
        # Hardened runtime + secure timestamp, as notarization requires.
        codesign --force --deep --options runtime --timestamp -s "$DEV_ID_APP" "$b"
    else
        codesign --force --deep -s - "$b"
    fi
    codesign --verify --deep --strict "$b"
    echo "  signed $(basename "$b") (${DEV_ID_APP:-ad-hoc})"
done

# ---------------------------------------------------------------- 3. component packages
mkdir -p "$WORK/scripts"
cp "$HERE/scripts/postinstall" "$WORK/scripts/postinstall"
chmod 755 "$WORK/scripts/postinstall"

build_component() {   # name, identifier
    local root="$WORK/root-$1" plist="$WORK/$1.plist"
    pkgbuild --analyze --root "$root" "$plist" >/dev/null
    # Always install to the standard folder: never "update" a copy found somewhere else.
    local i=0
    while /usr/libexec/PlistBuddy -c "Print :$i" "$plist" >/dev/null 2>&1; do
        # Newer pkgbuild versions leave the key out, so remove-then-add works either way.
        /usr/libexec/PlistBuddy -c "Delete :$i:BundleIsRelocatable" "$plist" >/dev/null 2>&1 || true
        /usr/libexec/PlistBuddy -c "Add :$i:BundleIsRelocatable bool false" "$plist"
        i=$((i + 1))
    done
    pkgbuild --root "$root" --component-plist "$plist" --identifier "$2" --version "$VERSION" \
             --install-location / --scripts "$WORK/scripts" "$WORK/$1.pkg" >/dev/null
    echo "  $1.pkg"
}
say "Packaging"
build_component au   com.asaudio.fazercrush.au
build_component vst3 com.asaudio.fazercrush.vst3

# ---------------------------------------------------------------- 4. product archive
mkdir -p "$WORK/resources"
sed "s/@VERSION@/$VERSION/g" "$HERE/welcome.html" > "$WORK/resources/welcome.html"
sed "s/@VERSION@/$VERSION/g" "$HERE/Distribution.xml" > "$WORK/Distribution.xml"

PKG="$DIST/Fazercrush $VERSION.pkg"
UNSIGNED="$WORK/Fazercrush-unsigned.pkg"
productbuild --distribution "$WORK/Distribution.xml" --resources "$WORK/resources" \
             --package-path "$WORK" "$UNSIGNED" >/dev/null

rm -f "$PKG"
if [ -n "${DEV_ID_INSTALLER:-}" ]; then
    productsign --sign "$DEV_ID_INSTALLER" "$UNSIGNED" "$PKG"
    if [ -n "${NOTARY_PROFILE:-}" ]; then
        say "Notarizing (a few minutes)"
        xcrun notarytool submit "$PKG" --keychain-profile "$NOTARY_PROFILE" --wait
        xcrun stapler staple "$PKG"
    fi
else
    mv "$UNSIGNED" "$PKG"
fi

cp "$HERE/How to install Fazercrush.txt" "$DIST/"

say "Done"
echo "  $PKG ($(du -h "$PKG" | cut -f1))"
echo "  $DIST/How to install Fazercrush.txt"
echo "  (dist is inside: $ROOT)"
[ -n "${DEV_ID_INSTALLER:-}" ] || echo "  (unsigned installer: friends open it once via Privacy & Security — see the txt)"
open -R "$PKG" 2>/dev/null || true
