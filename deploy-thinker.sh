#!/usr/bin/env bash
# Build, test, package AppImage, and deploy to thinker.lan:~/ELM327/elm327-diag.AppImage.
# Running as an AppImage enables JFramework's JSelfInstaller auto-updates from GitHub Releases.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

cmake --build "${SCRIPT_DIR}/build"
ctest --test-dir "${SCRIPT_DIR}/build" --output-on-failure
"${SCRIPT_DIR}/tools/make_appimage.sh" "${SCRIPT_DIR}/build"

VERSION="$(sed -n 's/^project(elm327-diag VERSION \([0-9][^ )]*\).*/\1/p' "${SCRIPT_DIR}/CMakeLists.txt")"
APPIMAGE="${SCRIPT_DIR}/build/elm327-diag-${VERSION}-x86_64.AppImage"

ssh thinker.lan "mkdir -p ~/ELM327"
scp -q "$APPIMAGE" thinker.lan:~/ELM327/elm327-diag.AppImage.new
ssh thinker.lan "chmod +x ~/ELM327/elm327-diag.AppImage.new && mv -f ~/ELM327/elm327-diag.AppImage.new ~/ELM327/elm327-diag.AppImage"
echo "Deployed v${VERSION} AppImage to thinker.lan:~/ELM327/elm327-diag.AppImage"
