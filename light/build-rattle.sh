#!/usr/bin/env bash
set -euo pipefail
base=$(cd "$(dirname "$0")/.." && pwd)
repo=$(realpath "${1:?Pass the root of the Rattle checkout}")
area=$(realpath -m "${2:-$base/.build/light}")
mkdir -p "$area" "$base/bin"
cd "$repo/rattle"
command -v antt >/dev/null
printf 'core %s/library/core/src/lib.rt\nos %s/rattle/os/lib.rt\nlight %s/light/native/main.rt os\n' "$PWD" "$base" "$base" >"$area/light-crates"
export JOBS=${JOBS:-3} ANTT_CACHE_DIR="$area/cache"
export WORK="$area/light-$(cat "$base"/light/native/*.rt "$base"/rattle/os/*.rt | sha256sum | cut -c1-16)"
export UNCOMPILED="$area/no-stubs"
: >"$UNCOMPILED"
reference/stage0/stage0.sh --unproved "$area/light-crates" "$area/light-rt"
if [[ -s "$WORK/stubs" ]]; then cat "$WORK/uncompiled" >&2; exit 1; fi
chmod +x "$area/light-rt"
install -m755 "$area/light-rt" "$base/bin/light-rt.new"
mv "$base/bin/light-rt.new" "$base/bin/light-rt"
