#!/usr/bin/env bash
set -euo pipefail
base=$(cd "$(dirname "$0")/.." && pwd)
repo=$(realpath "${1:?Pass the root of the Rattle checkout}")
area=$(realpath -m "${2:-$base/.build/matter}")
mkdir -p "$area" "$base/bin"
cd "$repo/rattle"
command -v antt >/dev/null
printf 'core %s/library/core/src/lib.rt\nos %s/rattle/os/lib.rt\npara %s/matter/para/main.rt os\n' "$PWD" "$base" "$base" >"$area/para-crates"
export JOBS=${JOBS:-3} ANTT_CACHE_DIR="$area/cache"
export WORK="$area/para-$(cat "$base"/matter/para/*.rt "$base"/rattle/os/*.rt | sha256sum | cut -c1-16)"
reference/stage0/stage0.sh --unproved "$area/para-crates" "$area/para-rt"
chmod +x "$area/para-rt"
python3 "$base/matter/tests/sg.py" "$area/para-rt"
install -m755 "$area/para-rt" "$base/bin/para-rt"
