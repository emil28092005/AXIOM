#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
unset AXIOM_RUST
export OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1
test -x bin/detector-rt
python3 -B layers/detector/test.py bin/detector-rt
./run.sh --scan96 sample/layers/free/4K.axp >/dev/null
test -x bin/peaks-rt
python3 -B matter/tests/peaks.py bin/peaks-rt
./run.sh --peaks sample/matter/auto --verify
test -x bin/para-rt
python3 matter/tests/sg.py bin/para-rt
test -x bin/bulk-rt
cmp quantum/ccq.csv matter/native/h2.csv
python3 matter/tests/radial.py bin/bulk-rt
./run.sh --matter-test
./run.sh --bridge-test
test -x bin/ensemble-rt
python3 tests/verlet.py bin/ensemble-rt
./bin/chemistry_tests
./run.sh --studio-test
test -x bin/kernel-rt
test -x bin/hydrogen-rt
test -x bin/vibration-rt
cmp quantum/native/model.rt quantum/src/model.rs
cmp quantum/vibration/levels.rt quantum/src/levels.rs
python3 tests/quantum.py bin/hydrogen-rt
python3 tests/levels.py bin/vibration-rt bin/hydrogen-rt
./run.sh --quantum-test
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
python3 physics/prepare.py "$scratch/app"
diff -ru rattle/app "$scratch/app"
cmp physics/io.rt rattle/os/lib.rt
python3 tests/physics.py bin/kernel-rt
QT_QPA_PLATFORM=offscreen ./run.sh --test
python3 tests/compare.py bin/kernel-rt sample/water.xyz "$scratch/reference.csv"
python3 tests/compare.py bin/kernel sample/water.xyz "$scratch/fast.csv"
cmp "$scratch/reference.csv" "$scratch/fast.csv"
cmp sample/comparison.csv "$scratch/reference.csv"
python3 tests/stability.py bin/kernel-rt
