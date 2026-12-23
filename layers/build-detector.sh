#!/usr/bin/env bash
set -euo pipefail
base=$(cd "$(dirname "$0")/.." && pwd)
repo=$(realpath "${1:?Pass the root of the Rattle checkout}")
area=$(realpath -m "${2:-$base/.build/matter}")
mkdir -p "$area" "$base/bin"
cd "$repo/rattle"
command -v antt >/dev/null
printf 'core %s/library/core/src/lib.rt\nos %s/rattle/os/lib.rt\ndetector %s/layers/detector/main.rt os\n' "$PWD" "$base" "$base" >"$area/detector-crates"
export JOBS=${JOBS:-3} ANTT_CACHE_DIR="$area/cache"
export WORK="$area/detector-$(cat "$base"/layers/detector/*.rt "$base"/rattle/os/*.rt | sha256sum | cut -c1-16)"
reference/stage0/stage0.sh --unproved "$area/detector-crates" "$area/detector-rt"
chmod +x "$area/detector-rt"
python3 "$base/layers/detector/test.py" "$area/detector-rt"
install -m755 "$area/detector-rt" "$base/bin/detector-rt"
