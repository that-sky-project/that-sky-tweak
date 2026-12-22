#!/usr/bin/env bash
# Build sky-toolkit with MSYS2 UCRT64 g++ and the HTML SDK.
set -e
cd "$(dirname "$0")"
export PATH="/c/msys64/ucrt64/bin:$PATH"
INC="-I./src -I D:/lvlc/code/HTModLoader/include -I D:/lvlc/code/that_sky_coord/mod/libraries/htmodloader/includes/imgui-1.92.2b"
LIB="D:/lvlc/code/that_sky_coord/mod/libraries/htmodloader/lib"
CFLAGS="-O2 -std=c++17 -ffunction-sections -fdata-sections -static -s -Wall -Wno-unused-function -Wno-unused-variable"
LFLAGS="-Wl,--gc-sections,-O2,--as-needed -L$LIB -lhtmodloader"
mkdir -p dist
rm -f dist/*.o dist/sky-toolkit.dll
for f in mod hooks utilmenu nativepage ui; do
  g++ $CFLAGS $INC -c src/$f.cpp -o dist/$f.o
done
g++ $CFLAGS dist/mod.o dist/hooks.o dist/utilmenu.o dist/nativepage.o dist/ui.o -shared -o dist/sky-toolkit.dll $LFLAGS
echo "OK -> dist/sky-toolkit.dll"
