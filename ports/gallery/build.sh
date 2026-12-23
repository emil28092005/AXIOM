#!/usr/bin/env bash
# Build the interactive scene for Linux with godot-cpp 4.5.
set -euo pipefail
cd "$(dirname "$0")"
bindings=$(realpath "${1:?Path to godot-cpp godot-4.5-stable}")
library=${2:-../../bin/libaxiom96.so}
include=${3:-../../layers}
if [ ! -f "$library" ] && [ -f ../../lib/libaxiom96.so ];then library=../../lib/libaxiom96.so;fi
if [ ! -f "$library" ];then library="$PWD/native/libaxiom96.so";fi
if [ ! -f "$include/axiom96.h" ] && [ -f ../../include/axiom96.h ];then include=../../include;fi
if [ ! -f "$include/axiom96.h" ];then include="$PWD/native";fi
if [[ "${AXIOM_SKIP_BINDINGS:-0}" != 1 ]]; then
    profile="$PWD/native/profile.json"
    (cd "$bindings"; scons platform=linux target=template_release arch=x86_64 build_profile="$profile" -j"${JOBS:-1}")
fi
if [[ ! "$library" -ef native/libaxiom96.so ]];then cp "$library" native/libaxiom96.so;fi
if [[ ! "$include/axiom96.h" -ef native/axiom96.h ]];then cp "$include/axiom96.h" native/axiom96.h;fi
"${CXX:-g++}" -std=c++20 "-ffile-prefix-map=$bindings=godot-cpp" -O3 -fPIC -fvisibility=hidden -fno-gnu-unique -shared \
  -I"$bindings/include" -I"$bindings/gen/include" -I"$bindings/gdextension" \
  native/layers.cpp "$bindings/bin/libgodot-cpp.linux.template_release.x86_64.a" \
  -Lnative -Wl,-rpath,'$ORIGIN' -Wl,-z,defs -laxiom96 -o native/libaxiom_gallery.so
cp "$bindings/LICENSE.md" native/GODOT-CPP-LICENSE.md
