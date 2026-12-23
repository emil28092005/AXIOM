#!/usr/bin/env bash
# Build the RPMD, vacuum and scattering GDExtensions. The C ABI remains independently usable.
set -euo pipefail
bindings=$(realpath "${1:?Path to godot-cpp godot-4.5-stable}")
cd "$(dirname "$0")"
library=${2:-../../bin/libaxiom_response.so}
if [[ ! -f $library && -f ../../lib/libaxiom_response.so ]];then library=../../lib/libaxiom_response.so;fi
if [[ ! -r $library ]];then echo "Build axiom_response first" >&2;exit 1;fi
if [[ "${AXIOM_SKIP_BINDINGS:-0}" != 1 ]]; then
    profile="$PWD/native/profile.json"
    (cd "$bindings"; scons platform=linux target=template_release arch=x86_64 build_profile="$profile" -j"${JOBS:-1}")
fi
if [[ ! "$library" -ef native/libaxiom_response.so ]];then
    install -m755 "$library" native/libaxiom_response.so.next
    mv native/libaxiom_response.so.next native/libaxiom_response.so
fi
"${CXX:-g++}" -std=c++20 "-ffile-prefix-map=$bindings=godot-cpp" -O3 -fPIC -fvisibility=hidden -fno-gnu-unique -shared -pthread \
  -I"$bindings/include" -I"$bindings/gen/include" -I"$bindings/gdextension" -I../response \
  native/response.cpp "$bindings/bin/libgodot-cpp.linux.template_release.x86_64.a" \
  -Lnative -Wl,-rpath,'$ORIGIN' -Wl,-z,defs -laxiom_response -o native/libaxiom_response_gd.so.next
mv native/libaxiom_response_gd.so.next native/libaxiom_response_gd.so
vacuum=${3:-"$(dirname "$library")/libaxiom_vacuum.so"}
if [[ ! -r $vacuum ]];then echo "Build axiom_vacuum first" >&2;exit 1;fi
if [[ ! "$vacuum" -ef native/libaxiom_vacuum.so ]];then
    install -m755 "$vacuum" native/libaxiom_vacuum.so.next
    mv native/libaxiom_vacuum.so.next native/libaxiom_vacuum.so
fi
"${CXX:-g++}" -std=c++20 "-ffile-prefix-map=$bindings=godot-cpp" -O3 -ffp-contract=off -fPIC -fvisibility=hidden -fno-gnu-unique -shared -pthread \
  -I"$bindings/include" -I"$bindings/gen/include" -I"$bindings/gdextension" -I../free \
  native/vacuum.cpp "$bindings/bin/libgodot-cpp.linux.template_release.x86_64.a" \
  -Lnative -Wl,-rpath,'$ORIGIN' -Wl,-z,defs -laxiom_vacuum -o native/libaxiom_vacuum_gd.so.next
mv native/libaxiom_vacuum_gd.so.next native/libaxiom_vacuum_gd.so
triad=${4:-"$(dirname "$library")/libaxiom_triad.so"}
if [[ -r $triad && -f ../../triad/axiom_triad.h ]];then
    if [[ ! "$triad" -ef native/libaxiom_triad.so ]];then
        install -m755 "$triad" native/libaxiom_triad.so.next
        mv native/libaxiom_triad.so.next native/libaxiom_triad.so
    fi
    "${CXX:-g++}" -std=c++20 "-ffile-prefix-map=$bindings=godot-cpp" -O3 -ffp-contract=off -fPIC -fvisibility=hidden -fno-gnu-unique -shared \
      -I"$bindings/include" -I"$bindings/gen/include" -I"$bindings/gdextension" -I../../triad \
      native/triad.cpp "$bindings/bin/libgodot-cpp.linux.template_release.x86_64.a" \
      -Lnative -Wl,-rpath,'$ORIGIN' -Wl,-z,defs -laxiom_triad -lz -o native/libaxiom_triad_gd.so.next
    mv native/libaxiom_triad_gd.so.next native/libaxiom_triad_gd.so
fi
cp "$bindings/LICENSE.md" native/GODOT-CPP-LICENSE.md
