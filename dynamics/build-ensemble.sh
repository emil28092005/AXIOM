#!/usr/bin/env bash
set -euo pipefail
base=$(cd "$(dirname "$0")/.." && pwd)
repo=$(realpath "${1:?Pass the root of the Rattle checkout}")
area=$(realpath -m "${2:-$base/.build/dynamics}")
mkdir -p "$area" "$base/bin"
cd "$repo/rattle"
command -v antt >/dev/null
printf 'core %s/library/core/src/lib.rt\nos %s/rattle/os/lib.rt\nensemble %s/dynamics/native/main.rt os\n' "$PWD" "$base" "$base" >"$area/ensemble-crates"
export JOBS=${JOBS:-3} ANTT_CACHE_DIR="$area/cache"
export WORK="$area/ensemble-$(cat "$base"/dynamics/native/*.rt "$base"/rattle/os/*.rt | sha256sum | cut -c1-16)"
reference/stage0/stage0.sh --unproved "$area/ensemble-crates" "$area/ensemble-rt"
chmod +x "$area/ensemble-rt"
python3 "$base/tests/verlet.py" "$area/ensemble-rt"
install -m755 "$area/ensemble-rt" "$base/bin/ensemble-rt"
