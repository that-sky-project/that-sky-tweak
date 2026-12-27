#!/usr/bin/env bash
# Build sky-toolkit with MinGW-w64 and the HTModLoader SDK.
set -euo pipefail
cd "$(dirname "$0")"
if [ -d /c/msys64/ucrt64/bin ]; then
  export PATH="/c/msys64/ucrt64/bin:$PATH"
fi

# Override these when linking against an SDK installed elsewhere.
SDK_DIR="${HTMODLOADER_SDK_DIR:-libraries/htmodloader}"
HTMODLOADER_INCLUDE="${HTMODLOADER_INCLUDE:-$SDK_DIR/include}"
IMGUI_INCLUDE="${IMGUI_INCLUDE:-$SDK_DIR/include/imgui}"
HTMODLOADER_LIB_DIR="${HTMODLOADER_LIB_DIR:-$SDK_DIR/lib}"
BUILD_DIR="${BUILD_DIR:-dist}"

CXXFLAGS=(-O2 -std=c++17 -ffunction-sections -fdata-sections -static -s -Wall -Wno-unused-function -Wno-unused-variable)
INCLUDES=(-Isrc -I"$HTMODLOADER_INCLUDE" -I"$IMGUI_INCLUDE")
LDFLAGS=(-Wl,--gc-sections,-O2,--as-needed -L"$HTMODLOADER_LIB_DIR" -lhtmodloader)

mkdir -p "$BUILD_DIR"
for source in mod hooks utilmenu nativepage ui friend_stars friend_panel; do
  g++ "${CXXFLAGS[@]}" "${INCLUDES[@]}" -c "src/$source.cpp" -o "$BUILD_DIR/$source.o"
done
g++ "${CXXFLAGS[@]}" "$BUILD_DIR/mod.o" "$BUILD_DIR/hooks.o" "$BUILD_DIR/utilmenu.o" "$BUILD_DIR/nativepage.o" "$BUILD_DIR/ui.o" \
  "$BUILD_DIR/friend_stars.o" "$BUILD_DIR/friend_panel.o" \
  -shared -o "$BUILD_DIR/sky-toolkit.dll" "${LDFLAGS[@]}"
echo "OK -> $BUILD_DIR/sky-toolkit.dll"

# Optional local post-build hook. Keep machine-specific paths out of releases.
if [[ -z "${CI:-}" && -f deploy.local.ps1 ]]; then
  pwsh -NoProfile -NonInteractive -File ./deploy.local.ps1 "$BUILD_DIR/sky-toolkit.dll"
fi
