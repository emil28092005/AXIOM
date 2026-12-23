#!/usr/bin/env bash
# Input: checkout of anthropics/rattle + compiled antt on PATH.
set -euo pipefail
base=$(cd "$(dirname "$0")" && pwd)
repo=$(realpath "${1:?Pass the root containing rattle and x86-model}")
area=$(realpath -m "${2:-$base/.build/reference}")
mkdir -p "$area" "$base/bin"
cd "$repo/rattle"
command -v antt >/dev/null
python3 "$base/physics/prepare.py" "$area/app"
mkdir -p "$area/os"
cp "$base/physics/io.rt" "$area/os/lib.rt"
printf 'core %s/library/core/src/lib.rt\nos %s/os/lib.rt\nwater %s/app/main.rt os\n' "$PWD" "$area" "$area" > "$area/crates"
export JOBS=${JOBS:-3}
export WORK="$area/work-$(cat "$area"/app/*.rt "$area"/os/*.rt | sha256sum | cut -c1-16)"
export ANTT_CACHE_DIR="$area/cache"
reference/stage0/stage0.sh --unproved "$area/crates" "$area/kernel-rt"
chmod +x "$area/kernel-rt"
python3 "$base/tests/physics.py" "$area/kernel-rt"
install -m755 "$area/kernel-rt" "$base/bin/kernel-rt"
