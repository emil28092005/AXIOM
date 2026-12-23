#!/usr/bin/env bash
set -euo pipefail
base=$(cd "$(dirname "$0")/.." && pwd)
repo=$(realpath "${1:?Pass the root of the Rattle checkout}")
area=$(realpath -m "${2:-$base/.build/triad}")
mkdir -p "$area" "$base/bin"
cd "$repo/rattle"
command -v antt >/dev/null
printf 'core %s/library/core/src/lib.rt\nos %s/rattle/os/lib.rt\ntriad %s/triad/native/main.rt os\n' "$PWD" "$base" "$base" >"$area/triad-crates"
export JOBS=${JOBS:-3} ANTT_CACHE_DIR="$area/cache"
export WORK="$area/triad-$(cat "$base"/triad/native/*.rt "$base"/rattle/os/*.rt | sha256sum | cut -c1-16)"
export UNCOMPILED="$area/no-stubs"
: >"$UNCOMPILED"
reference/stage0/stage0.sh --unproved "$area/triad-crates" "$area/triad-rt"
if [[ -s "$WORK/stubs" ]]; then cat "$WORK/uncompiled" >&2; exit 1; fi
chmod +x "$area/triad-rt"
install -m755 "$area/triad-rt" "$base/bin/triad-rt.new"
mv "$base/bin/triad-rt.new" "$base/bin/triad-rt"
