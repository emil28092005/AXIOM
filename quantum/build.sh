#!/usr/bin/env bash
set -euo pipefail
base=$(cd "$(dirname "$0")/.." && pwd)
repo=$(realpath "${1:?Pass the root of the Rattle checkout}")
area=$(realpath -m "${2:-$base/.build/quantum}")
mkdir -p "$area" "$base/bin"
cd "$repo/rattle"
command -v antt >/dev/null
cmp "$base/quantum/native/model.rt" "$base/quantum/src/model.rs"
printf 'core %s/library/core/src/lib.rt\nos %s/rattle/os/lib.rt\nhydrogen %s/quantum/native/main.rt os\n' "$PWD" "$base" "$base" >"$area/quantum-crates"
export JOBS=${JOBS:-3} ANTT_CACHE_DIR="$area/cache"
export WORK="$area/hydrogen-$(cat "$base"/quantum/native/*.rt "$base"/rattle/os/*.rt | sha256sum | cut -c1-16)"
reference/stage0/stage0.sh --unproved "$area/quantum-crates" "$area/hydrogen-rt"
chmod +x "$area/hydrogen-rt"
python3 "$base/tests/quantum.py" "$area/hydrogen-rt"
install -m755 "$area/hydrogen-rt" "$base/bin/hydrogen-rt"
