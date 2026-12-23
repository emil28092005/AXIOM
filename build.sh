#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
build=${AXIOM_BUILD:-.build/release}
cmake -S . -B "$build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$build" --parallel "${JOBS:-1}"
ctest --test-dir "$build" --output-on-failure
mkdir -p bin
for artifact in kernel hydrogen vibration ensemble chemistry_tests matter/libaxiom_matter.so matter/axiom-run matter/axiom-ground libaxiom96.so axiom-layers thermal/axiom-thermal thermal/axiom-isobar thermal/response/libaxiom_response.so thermal/free/libaxiom_vacuum.so thermal/free/axiom-vacuum-paths triad/libaxiom_triad.so triad/axiom-triad-example triad/wave/axiom-wave light/libaxiom_light.so light/axiom-light-example axiom; do
    name=${artifact##*/}
    install -m755 "$build/$artifact" "bin/$name.next"
    mv "bin/$name.next" "bin/$name"
done
if [[ -f ports/gallery/native/libaxiom_gallery.so ]]; then
    install -m755 bin/libaxiom96.so ports/gallery/native/libaxiom96.so.next
    mv ports/gallery/native/libaxiom96.so.next ports/gallery/native/libaxiom96.so
fi
if [[ -f thermal/view/native/libaxiom_triad_gd.so ]];then
    install -m755 bin/libaxiom_triad.so thermal/view/native/libaxiom_triad.so.next
    mv thermal/view/native/libaxiom_triad.so.next thermal/view/native/libaxiom_triad.so
fi
if [[ -f thermal/view/native/libaxiom_response_gd.so ]]; then
    install -m755 bin/libaxiom_vacuum.so thermal/view/native/libaxiom_vacuum.so.next
    mv thermal/view/native/libaxiom_vacuum.so.next thermal/view/native/libaxiom_vacuum.so
    install -m755 bin/libaxiom_response.so thermal/view/native/libaxiom_response.so.next
    mv thermal/view/native/libaxiom_response.so.next thermal/view/native/libaxiom_response.so
fi
# Keep the Godot port on the same ABI implementation as the laboratory.
if [[ -f ports/godot/project/bin/libaxiom_gd.so ]]; then
    install -m755 bin/libaxiom_matter.so ports/godot/project/bin/libaxiom_matter.so.next
    mv ports/godot/project/bin/libaxiom_matter.so.next ports/godot/project/bin/libaxiom_matter.so
fi
