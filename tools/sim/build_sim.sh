#!/usr/bin/env bash
# Builds the desktop preview tool. Needs g++ and git. Adafruit GFX is fetched into tools/sim/.gfx (git-ignored).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
gfx="$here/.gfx"
[ -d "$gfx" ] || git clone -q --depth 1 https://github.com/adafruit/Adafruit-GFX-Library.git "$gfx"
g++ -std=c++17 -O2 -DARDUINO=100 -I"$here/shim" -I"$gfx/src" -I"$here/../../firmware/include" \
  "$here/sim.cpp" "$gfx/src/Adafruit_GFX.cpp" -o "$here/.gfxsim"
echo "built $here/.gfxsim"
