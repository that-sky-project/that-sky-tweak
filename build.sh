#!/usr/bin/env bash
# Build sky-toolkit with MinGW-w64 and the HTModLoader SDK.
set -euo pipefail
cd "$(dirname "$0")"
if [ -d /c/msys64/ucrt64/bin ]; then
  export PATH="/c/msys64/ucrt64/bin:$PATH"
fi

# Override these in CI or when using an SDK installed elsewhere.
HTMODLOADER_INCLUDE="${HTMODLOADER_INCLUDE:-D:/lvlc/code/HTModLoader/include}"
IMGUI_INCLUDE="${IMGUI_INCLUDE:-D:/lvlc/code/that_sky_coord/mod/libraries/htmodloader/includes/imgui-1.92.2b}"
HTMODLOADER_LIB_DIR="${HTMODLOADER_LIB_DIR:-D:/lvlc/code/that_sky_coord/mod/libraries/htmodloader/lib}"
BUILD_DIR="${BUILD_DIR:-dist}"

CXXFLAGS=(-O2 -std=c++17 -ffunction-sections -fdata-sections -static -s -Wall -Wno-unused-function -Wno-unused-variable)
INCLUDES=(-Isrc -I"$HTMODLOADER_INCLUDE" -I"$IMGUI_INCLUDE")
LDFLAGS=(-Wl,--gc-sections,-O2,--as-needed -L"$HTMODLOADER_LIB_DIR" -lhtmodloader)

mkdir -p "$BUILD_DIR"
for source in mod hooks utilmenu nativepage ui; do
  g++ "${CXXFLAGS[@]}" "${INCLUDES[@]}" -c "src/$source.cpp" -o "$BUILD_DIR/$source.o"
done
g++ "${CXXFLAGS[@]}" "$BUILD_DIR/mod.o" "$BUILD_DIR/hooks.o" "$BUILD_DIR/utilmenu.o" "$BUILD_DIR/nativepage.o" "$BUILD_DIR/ui.o" \
  -shared -o "$BUILD_DIR/sky-toolkit.dll" "${LDFLAGS[@]}"
echo "OK -> $BUILD_DIR/sky-toolkit.dll"
