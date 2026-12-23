#!/usr/bin/env bash
# Build the Godot 4.5 Linux extension against the public header only.
set -euo pipefail
cd "$(dirname "$0")"
bindings=$(realpath "${1:?Path to godot-cpp godot-4.5-stable}")
lib=$(realpath "${2:-../../bin/libaxiom_matter.so}")
out=project/bin
mkdir -p "$out"
if [[ "${AXIOM_SKIP_BINDINGS:-0}" != 1 ]]; then
    profile="$PWD/profile.json"
    (cd "$bindings"; scons platform=linux target=template_release arch=x86_64 build_profile="$profile" -j"${JOBS:-1}")
fi
cp "$lib" "$out/libaxiom_matter.so"
"${CXX:-g++}" -std=c++20 "-ffile-prefix-map=$bindings=godot-cpp" -O3 -fPIC -fvisibility=hidden -fno-gnu-unique -shared \
    -I../../matter/include -I"$bindings/include" -I"$bindings/gen/include" -I"$bindings/gdextension" \
    bridge.cpp "$bindings/bin/libgodot-cpp.linux.template_release.x86_64.a" \
    -L"$out" -Wl,-rpath,'$ORIGIN' -Wl,-z,defs -laxiom_matter -o "$out/libaxiom_gd.so"
cp "$bindings/LICENSE.md" GODOT-CPP-LICENSE.md
