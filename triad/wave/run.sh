#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
program=${AXIOM_WAVE_PROGRAM:-"$root/bin/axiom-wave"}
if [[ ! -x "$program" && -x "$root/build.sh" ]];then "$root/build.sh" >&2;fi
case "${1:-}" in
  ""|--help)
    echo './AXIOM --wave3 DIRECTORY [--basis cc-pvtz|cc-pvdz] [options]'
    exec "$program" --help ;;
  --check-fft) exec "$program" "$@" ;;
esac
basis=cc-pvtz
args=()
while (($#));do
    if [[ $1 == --basis ]];then
        case "${2:-}" in
          cc-pvtz|cc-pvdz) basis=$2 ;;
          *) echo 'Use --basis cc-pvdz or cc-pvtz.' >&2; exit 2 ;;
        esac
        shift
    else
        args+=("$1")
    fi
    shift
done
exec "$program" "$root/triad/data/$basis.bin" "${args[@]}"
