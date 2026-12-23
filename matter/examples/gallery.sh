#!/usr/bin/env bash
# Regenerate all packaged experiments with the installed command-line engine.
set -euo pipefail
cd "$(dirname "$0")/../.."
engine=${AXIOM_RUN:-"$PWD/bin/axiom-run"}
work=${1:-"$PWD/.build/series"}
mkdir -p "$work" sample/matter
record(){
    "$engine" "$1" "$work/$1" --frames --verify
    python3 matter/examples/record.py "$work/$1" "sample/matter/$1.axr" --name "$2" --focus "$3"
    cp "$work/$1/series.csv" "sample/matter/$1.csv"
}
record argon "Аргон · полный цикл" cold
record hydrogen "Образование H₂" isolated
record water "Капля воды" drop
record merge "Столкновение капель" start
record silicon "Закалка кремния" solid
record ice "Таяние льда" ice
