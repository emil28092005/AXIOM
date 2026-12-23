#!/usr/bin/env bash
set -euo pipefail
base=$(cd "$(dirname "$0")/.." && pwd)
repo=$(realpath "${1:?Pass the root of the Rattle checkout}")
area=$(realpath -m "${2:-$base/.build/matter}")
mkdir -p "$area" "$base/bin"
cd "$repo/rattle"
command -v antt >/dev/null
printf 'core %s/library/core/src/lib.rt\nos %s/rattle/os/lib.rt\npeaks %s/matter/peaks/main.rt os\n' "$PWD" "$base" "$base" >"$area/peaks-crates"
export JOBS=${JOBS:-3} ANTT_CACHE_DIR="$area/cache"
export WORK="$area/peaks-$(cat "$base"/matter/peaks/*.rt "$base"/rattle/os/*.rt | sha256sum | cut -c1-16)"
reference/stage0/stage0.sh --unproved "$area/peaks-crates" "$area/peaks-rt"
chmod +x "$area/peaks-rt"
python3 "$base/matter/tests/peaks.py" "$area/peaks-rt"
install -m755 "$area/peaks-rt" "$base/bin/peaks-rt"
