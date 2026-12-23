#!/usr/bin/env bash
set -euo pipefail
base=$(cd "$(dirname "$0")/.." && pwd)
repo=$(realpath "${1:?Pass the root of the Rattle checkout}")
area=$(realpath -m "${2:-$base/.build/matter}")
mkdir -p "$area" "$base/bin"
cd "$repo/rattle"
command -v antt >/dev/null
printf 'core %s/library/core/src/lib.rt\nos %s/rattle/os/lib.rt\nbulk %s/matter/native/main.rt os\n' "$PWD" "$base" "$base" >"$area/bulk-crates"
export JOBS=${JOBS:-3} ANTT_CACHE_DIR="$area/cache"
export WORK="$area/bulk-$(cat "$base"/matter/native/*.rt "$base"/rattle/os/*.rt | sha256sum | cut -c1-16)"
reference/stage0/stage0.sh --unproved "$area/bulk-crates" "$area/bulk-rt"
chmod +x "$area/bulk-rt"
python3 "$base/matter/tests/radial.py" "$area/bulk-rt"
install -m755 "$area/bulk-rt" "$base/bin/bulk-rt"
