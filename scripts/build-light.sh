#!/usr/bin/env bash
# Native runtime for the photon and H3 experiments. No Qt or GPU jobs here.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"
case "${1:-}" in
    ""|--cli) ;;
    *) echo 'Usage: ./scripts/build-light.sh [--cli]' >&2; exit 2 ;;
esac
command -v rustc >/dev/null
mkdir -p bin
for part in light triad; do
    name=libaxiom_$part.so
    (cd "$part"
     rustc -C opt-level=3 -C panic=abort -C "link-arg=-Wl,-soname,$name" \
        --crate-type cdylib --edition 2021 --crate-name "axiom_$part" fast.rs -o "../bin/$name.next")
    mv "bin/$name.next" "bin/$name"
done
if [[ ${1:-} != --cli ]]; then
    build=${AXIOM_LIGHT_BUILD:-.build/matter-light}
    cmake -S matter -B "$build" -DCMAKE_BUILD_TYPE=Release
    cmake --build "$build" --target axiom_matter --parallel "${JOBS:-1}"
    install -m755 "$build/libaxiom_matter.so" bin/libaxiom_matter.so.next
    mv bin/libaxiom_matter.so.next bin/libaxiom_matter.so
fi
printf '%s\n' 'AXIOM   ./AXIOM --photons runs/first --input light/data/primary.axl --verify'
