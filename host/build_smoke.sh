#!/bin/sh
# Builds the host smoke test with host clang (Windows or Linux).
# Usage: sh host/build_smoke.sh <path-to-pinstant-sdk>
set -e
SDK=${1:?sdk path}
cd "$(dirname "$0")/.."
mkdir -p host/out host/obj
FLAGS="-O1 -g -std=c++17 -fno-exceptions -fno-rtti -DPINSTANT=1 -DPINSTANT_HOST=1 -DLUA_USE_LONGJMP -nostdinc++ -isystem src/compat -isystem $SDK/include/c++ -Ivendor/fake-08/source -Ivendor/fake-08/libs/z8lua -Ivendor/fake-08/libs/lodepng -w -D_CRT_SECURE_NO_WARNINGS -DNOMINMAX -DWIN32_LEAN_AND_MEAN"
OBJS=""
for f in host/smoke.cpp src/z8lua/*.cpp vendor/fake-08/source/Audio.cpp vendor/fake-08/source/Input.cpp vendor/fake-08/source/cart.cpp \
  vendor/fake-08/source/emojiconversion.cpp vendor/fake-08/source/filehelpers.cpp vendor/fake-08/source/filter.cpp vendor/fake-08/source/fontdata.cpp \
  vendor/fake-08/source/graphics.cpp vendor/fake-08/source/mathhelpers.cpp vendor/fake-08/source/nibblehelpers.cpp vendor/fake-08/source/picoluaapi.cpp \
  vendor/fake-08/source/printHelper.cpp vendor/fake-08/source/stringToDataHelpers.cpp vendor/fake-08/source/synth.cpp vendor/fake-08/source/vm.cpp \
  vendor/fake-08/libs/lodepng/lodepng.cpp; do
  o=host/obj/$(echo $f | tr '/' '_').o
  clang++ $FLAGS -c $f -o $o &
  OBJS="$OBJS $o"
done
wait
clang++ $OBJS -o host/out/smoke.exe
echo built host/out/smoke.exe
