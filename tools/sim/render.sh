#!/bin/bash
# Render every skin with the real firmware drawing code (no hardware needed).
#   tools/sim/render.sh            -> docs/skins/<skin>.png, <skin>.gif, <skin>-m5.png
# Needs: clang++ (Xcode CLT), ffmpeg, and firmware/.lib/Seeed_GFX2 (fonts; run firmware/flash.sh once).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
FONT="$ROOT/firmware/.lib/Seeed_GFX2/src/font"
OUT="$ROOT/docs/skins"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$OUT"

# The Command Line Tools linker can be older than the newest SDK; use the first SDK it can link against.
echo 'int main(){}' > "$TMP/t.cpp"
SYSROOT=""
for sdk in "" /Library/Developer/CommandLineTools/SDKs/MacOSX*.sdk; do
  if clang++ ${sdk:+-isysroot "$sdk"} "$TMP/t.cpp" -o "$TMP/t" 2>/dev/null; then SYSROOT="$sdk"; break; fi
done
SR=(${SYSROOT:+-isysroot "$SYSROOT"})
clang "${SR[@]}" -O2 -w -I "$ROOT/tools/sim/stub" -I "$FONT" -c "$FONT/Font16.c" -o "$TMP/font16.o"
clang++ "${SR[@]}" -std=c++17 -O2 -w -I "$ROOT/tools/sim/stub" -I "$FONT" -I "$FONT/.." \
  -I "$ROOT/firmware/libraries/ClaudeBuddy/src" \
  "$ROOT/tools/sim/sim.cpp" "$TMP/font16.o" -o "$TMP/sim"

SKINS=(bits blobs spuds boos)
for i in "${!SKINS[@]}"; do
  s="${SKINS[$i]}"
  # XIAO 320x172: animated loop + still
  "$TMP/sim" "$i" 320 172 90 "$TMP/${s}_"
  ffmpeg -loglevel error -y -framerate 30 -i "$TMP/${s}_%04d.ppm" \
    -vf "scale=640:344:flags=neighbor,split[a][b];[a]palettegen=max_colors=128[p];[b][p]paletteuse=dither=none" \
    "$OUT/$s.gif"
  ffmpeg -loglevel error -y -i "$TMP/${s}_0045.ppm" -vf "scale=640:344:flags=neighbor" "$OUT/$s.png"
  # M5StickC Plus 240x135 still
  "$TMP/sim" "$i" 240 135 46 "$TMP/${s}_m5_"
  ffmpeg -loglevel error -y -i "$TMP/${s}_m5_0045.ppm" -vf "scale=480:270:flags=neighbor" "$OUT/$s-m5.png"
  echo "rendered $s"
done
