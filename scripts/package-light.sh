#!/usr/bin/env bash
# Prepare the Linux checkpoint from a Git checkout with local release binaries.
set -euo pipefail
if [[ $# != 1 ]]; then
    echo 'Usage: ./scripts/package-light.sh NEW_DIRECTORY' >&2
    exit 2
fi
out=$(realpath -m -- "$1")
cd "$(dirname "$0")/.."
runtime=ports/godot/runtime/godot
native=thermal/view/native
required=(bin/{light-rt,triad-rt,libaxiom_light.so,libaxiom_triad.so,libaxiom_matter.so,axiom-wave,axiom-triad-example,axiom-light-example}
          "$runtime" "$native/libaxiom_triad_gd.so")
for f in "${required[@]}"; do
    if [[ ! -x "$f" ]]; then echo "Missing executable or library: $f" >&2; exit 1; fi
done
mkdir -- "$out"
# Only copy tracked assets and the explicit runtime list. No Godot imports or local histories.
git ls-files -z -- .gitattributes CHECKPOINT.md LIGHT light triad notices rattle/os \
    layers/{geometry96,inspect96}.py analysis/shells.py matter/python/axiom.py \
    thermal/open.sh thermal/view/{ink.gd,record.gd,project.godot,.godot/global_script_class_cache.cfg} \
    "$native"/{triad.gd,triad.gdextension,triad.cpp,GODOT-CPP-LICENSE.md} \
    ports/godot/{notices,runtime} | tar -cf - --null -T - | tar -C "$out" -xf -
mkdir -p "$out/bin"
cp -a --parents "${required[@]}" "$out/"
cp -a bin/libaxiom_triad.so "$out/$native/"
cp -a docs/images/light.png "$out/Кадр.png"
cp scripts/light/README.md.in "$out/README.md"
install -m755 scripts/light/AXIOM "$out/AXIOM"
cd "$out"
sed -i -e 's/Тепловой опыт/Полфемтосекунды/g' -e '/^run\/main_scene=/d' thermal/view/project.godot
sed -i '/^\.\/AXIOM --vacuum /,/^\.\/AXIOM --thermal --test/d' thermal/open.sh
find . -type f ! -name SHA256SUMS -print0 | LC_ALL=C sort -z | xargs -0 sha256sum >SHA256SUMS
echo "AXIOM Light: $out"
