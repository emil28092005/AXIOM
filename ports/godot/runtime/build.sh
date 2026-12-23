#!/usr/bin/env bash
# Standalone runner for the two local projects, never installed system-wide.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
if [[ $# != 2 ]]; then
    printf '%s\n' 'Usage: build.sh godot-4.8-stable.tar.xz /new/output/directory' >&2
    exit 2
fi
src=$(realpath -- "$1")
sha256=c2686fa37cee39830d25424722d9d17a2c942e062efab5792cc0faeae43303d4
test "$(sha256sum < "$src" | cut -d' ' -f1)" = "$sha256" || { echo "Unexpected Godot archive" >&2; exit 1; }
mkdir -- "$2"
cd -- "$2"
tar -xJf "$src"
cd godot-4.8-stable
patch -p1 < "$here/wayland-shutdown.patch"
scons -j"${JOBS:-1}" platform=linuxbsd target=template_release arch=x86_64 use_static_cpp=no disable_path_overrides=no optimize=size lto=none debug_symbols=no accesskit=no vulkan=yes opengl3=no x11=yes wayland=yes \
    modules_enabled_by_default=no \
    module_freetype_enabled=yes \
    module_gdscript_enabled=yes \
    module_glslang_enabled=yes \
    module_gltf_enabled=yes \
    module_meshoptimizer_enabled=yes \
    module_svg_enabled=yes \
    module_text_server_adv_enabled=yes \
    module_msdfgen_enabled=yes \
    module_godot_physics_2d_enabled=yes \
    module_godot_physics_3d_enabled=yes \
    module_jpg_enabled=yes \
    module_webp_enabled=yes \
    module_mbedtls_enabled=yes \
    module_zip_enabled=yes
strip --strip-unneeded -o ../godot bin/godot.linuxbsd.template_release.x86_64
chmod 755 ../godot
../godot --version
