#!/usr/bin/env bash
# Package elm327-diag as the Linux self-updating AppImage:
#   build/elm327-diag-<version>-x86_64.AppImage
#
# Matches JFramework's JRelease / JSelfInstaller contract:
#   - Linux asset suffix: -x86_64.AppImage
#   - Verified against SHA256SUMS in the GitHub release
#   - Replaced atomically via $APPIMAGE on close

set -euo pipefail

HERE="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="${1:-$HERE/build}"

VERSION="$(sed -n 's/^project(elm327-diag VERSION \([0-9][^ )]*\).*/\1/p' "$HERE/CMakeLists.txt")"
[ -n "$VERSION" ] || { echo "make_appimage: could not read version from CMakeLists.txt" >&2; exit 1; }

OUT="$BUILD/elm327-diag-$VERSION-x86_64.AppImage"

export PATH="$HOME/.local/bin:$PATH"
command -v appimagetool >/dev/null || { echo "make_appimage: appimagetool is not on PATH" >&2; exit 1; }

[ -x "$BUILD/elm327-diag" ]  || { echo "make_appimage: $BUILD/elm327-diag missing — build first" >&2; exit 1; }
[ -x "$BUILD/elm327-probe" ] || { echo "make_appimage: $BUILD/elm327-probe missing — build first" >&2; exit 1; }

APPDIR="$BUILD/AppDir"
rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin"

cp "$BUILD/elm327-diag"  "$APPDIR/usr/bin/"
cp "$BUILD/elm327-probe" "$APPDIR/usr/bin/"
cp "$HERE/assets/elm327-diag.png" "$APPDIR/elm327-diag.png"

cat > "$APPDIR/elm327-diag.desktop" <<EOF
[Desktop Entry]
Name=ELM327 OBD-II Diagnostics
Comment=Native OBD-II / ELM327 Bluetooth diagnostic suite
Exec=elm327-diag
Icon=elm327-diag
Terminal=false
Type=Application
Categories=Utility;
StartupWMClass=elm327-diag
EOF

cat > "$APPDIR/AppRun" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
case "${1:-}" in
    probe|elm327-probe) shift; exec "$HERE/usr/bin/elm327-probe" "$@" ;;
esac
exec "$HERE/usr/bin/elm327-diag" "$@"
EOF
chmod +x "$APPDIR/AppRun"

TMP="$OUT.building"
rm -f "$TMP"
ARCH=x86_64 appimagetool --no-appstream "$APPDIR" "$TMP" > "$BUILD/appimagetool.log" 2>&1 \
    || { echo "make_appimage: appimagetool failed — see $BUILD/appimagetool.log" >&2; tail -10 "$BUILD/appimagetool.log" >&2; exit 1; }
mv -f "$TMP" "$OUT"
chmod +x "$OUT"
echo "Built AppImage: $OUT"
