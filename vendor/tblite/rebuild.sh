#!/usr/bin/env bash
# Rebuild the replaceable LGPL library and regenerate the Gaussian basis.
# Example: ./vendor/tblite/rebuild.sh /tmp/tblite-axiom
set -euo pipefail
base=$(cd "$(dirname "$0")" && pwd)
dest=$(realpath -m "${1:-$base/../../.build/tblite}")
mkdir -p "$dest"
cd "$base"
echo 'cb6c90ccb14e9ad970bde7f57b49ab8558ac42996614bc703423f95abe2a7339  tblite-0.8.0.tar.gz' | sha256sum -c -
cd "$dest"
if [[ ! -e tblite-0.8.0/subprojects/tblite/meson.build ]]; then
    tar -xzf "$base/tblite-0.8.0.tar.gz"
fi
# Fedora names this OpenMP-enabled BLAS library openblaso.
# Set BLAS=openblas for an OpenBLAS installation with that linker name.
meson setup build tblite-0.8.0/subprojects/tblite --buildtype release --wrap-mode=nodownload \
    -Dopenmp=false -Dddx=false -Dpython=false -Dapi=true -Dlapack=custom \
    -Dcustom_libraries="${BLAS:-openblaso}" -Ddefault_library=shared \
    -Dhdf5=disabled -Dtrexio=disabled -Dmctc-lib:default_library=static \
    -Ddftd4:default_library=static -Ds-dftd3:default_library=static \
    -Dmulticharge:default_library=static -Dtoml-f:tests=false \
    -Dtoml-f:default_library=static -Dmstore:default_library=static
ninja -j "${JOBS:-4}" -C build libtblite.so.0.8.0
incs=()
while IFS= read -r path;do incs+=("-I$path"); done < <(find build -name '*.mod' -printf '%h\n' | sort -u)
"${FC:-gfortran}" ${FFLAGS:-} "${incs[@]}" "$base/basis.f90" -Lbuild -ltblite -o basis
LD_LIBRARY_PATH="$PWD/build:${LD_LIBRARY_PATH:-}" ./basis >basis.inc
cp build/libtblite.so.0.8.0 libtblite.so.0
echo "Results in $dest: libtblite.so.0 and basis.inc. The application files have not been changed."
