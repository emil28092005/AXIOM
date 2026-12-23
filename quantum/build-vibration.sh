#!/usr/bin/env bash
set -euo pipefail
base=$(cd "$(dirname "$0")/.." && pwd)
repo=$(realpath "${1:?Pass the root of the Rattle checkout}")
area=$(realpath -m "${2:-$base/.build/quantum}")
mkdir -p "$area" "$base/bin"
cd "$repo/rattle"
command -v antt >/dev/null
cmp "$base/quantum/vibration/levels.rt" "$base/quantum/src/levels.rs"
printf 'core %s/library/core/src/lib.rt\nos %s/rattle/os/lib.rt\nvibration %s/quantum/vibration/main.rt os\n' "$PWD" "$base" "$base" >"$area/vibration-crates"
export JOBS=${JOBS:-3} ANTT_CACHE_DIR="$area/cache"
export WORK="$area/vibration-$(cat "$base"/quantum/vibration/*.rt "$base"/rattle/os/*.rt | sha256sum | cut -c1-16)"
reference/stage0/stage0.sh --unproved "$area/vibration-crates" "$area/vibration-rt"
chmod +x "$area/vibration-rt"
python3 "$base/tests/levels.py" "$area/vibration-rt"
install -m755 "$area/vibration-rt" "$base/bin/vibration-rt"
