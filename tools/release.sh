#!/usr/bin/env bash
# Build, test, package AppImage + SHA256SUMS, tag, push, and publish a GitHub release
# compatible with JFramework's JAppUpdater (jaytektas/elm327-diag).
#
# Usage:
#   ./tools/release.sh                 # release current version in CMakeLists.txt
#   ./tools/release.sh 0.2.0           # bump version to 0.2.0, commit, tag, build & publish
#   ./tools/release.sh --local-only    # build release folder + SHA256SUMS without pushing

set -euo pipefail

HERE="$(cd "$(dirname "$0")/.." && pwd)"
cd "$HERE"

LOCAL_ONLY=0
NEW_VER=""
NOTES=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        --local-only) LOCAL_ONLY=1; shift ;;
        --notes)      NOTES="${2:-}"; shift 2 ;;
        -*)           echo "Unknown flag: $1" >&2; exit 1 ;;
        *)            NEW_VER="$1"; shift ;;
    esac
done

if [ -n "$NEW_VER" ]; then
    NEW_VER="${NEW_VER#v}"
    sed -i "s/^project(elm327-diag VERSION [0-9][^ )]*/project(elm327-diag VERSION $NEW_VER/" CMakeLists.txt
    echo "Bumped CMakeLists.txt version -> $NEW_VER"
fi

VERSION="$(sed -n 's/^project(elm327-diag VERSION \([0-9][^ )]*\).*/\1/p' CMakeLists.txt)"
[ -n "$VERSION" ] || { echo "release.sh: could not read version" >&2; exit 1; }
TAG="v$VERSION"

echo "=== Building elm327-diag $TAG ==="
if [ ! -f build/build.ninja ]; then
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$HOME/jframework-sdk"
fi
cmake --build build
ctest --test-dir build --output-on-failure

echo "=== Packaging AppImage ==="
./tools/make_appimage.sh build

APPIMAGE_NAME="elm327-diag-$VERSION-x86_64.AppImage"
REL_DIR="$HERE/release/$TAG"
rm -rf "$REL_DIR"
mkdir -p "$REL_DIR"
cp "build/$APPIMAGE_NAME" "$REL_DIR/$APPIMAGE_NAME"

(cd "$REL_DIR" && sha256sum "$APPIMAGE_NAME" > SHA256SUMS)
echo "=== Release artifacts in $REL_DIR ==="
ls -lh "$REL_DIR"
cat "$REL_DIR/SHA256SUMS"

if [ "$LOCAL_ONLY" -eq 1 ]; then
    echo "Local-only release prepared at $REL_DIR"
    exit 0
fi

# Commit version bump if CMakeLists.txt changed
if ! git diff --quiet CMakeLists.txt; then
    git add CMakeLists.txt
    git commit -m "Release $TAG"
fi

if ! git rev-parse "$TAG" >/dev/null 2>&1; then
    git tag -a "$TAG" -m "Release $TAG"
fi

git push origin HEAD
git push origin "$TAG"

if gh release view "$TAG" >/dev/null 2>&1; then
    echo "Release $TAG already exists on GitHub — uploading/replacing assets..."
    gh release upload "$TAG" "$REL_DIR/$APPIMAGE_NAME" "$REL_DIR/SHA256SUMS" --clobber
else
    if [ -n "$NOTES" ]; then
        gh release create "$TAG" "$REL_DIR/$APPIMAGE_NAME" "$REL_DIR/SHA256SUMS" \
            --title "ELM327 OBD-II Diagnostics $TAG" \
            --notes "$NOTES"
    else
        gh release create "$TAG" "$REL_DIR/$APPIMAGE_NAME" "$REL_DIR/SHA256SUMS" \
            --title "ELM327 OBD-II Diagnostics $TAG" \
            --generate-notes
    fi
fi

echo "Published GitHub release $TAG!"
