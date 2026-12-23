#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
if [[ ${1:-} == --gallery || ${1:-} == --live96 ]];then
    gallery="$here/../gallery"
    if [[ -x "$here/gallery/open.sh" ]];then gallery="$here/gallery";fi
    exec "$gallery/open.sh" "$@"
fi
engine=${GODOT:-}
if [[ -z "$engine" ]]; then
    for candidate in "$here/runtime/godot" godot4 godot; do
        if command -v "$candidate" >/dev/null 2>&1; then engine=$candidate; break; fi
    done
fi
if [[ -z "$engine" ]]; then
    printf '%s\n' 'Нужен Godot 4.8 или 4.5.1 для Linux. Укажите путь в GODOT или распакуйте полную сборку с runtime/.' >&2
    exit 1
fi
args=(--path "$here/project")
# Prefer the running compositor on pure Wayland desktops. Leave explicit
# display selection and the headless test runner untouched.
if [[ -n ${WAYLAND_DISPLAY:-} && -z ${DISPLAY:-} && ${1:-} != --test ]]; then
    case " $* " in
        *" --display-driver "*|*" --headless "*) ;;
        *) args+=(--display-driver wayland) ;;
    esac
fi
if [[ ${1:-} == --echo16 ]];then
    shift
    set -- --echo "$here/project/heat.axv" "$@"
fi
case "${1:-}" in
    --test)
        scratch=$(mktemp -d)
        trap 'rm -rf -- "$scratch"' EXIT
        export HOME="$scratch" XDG_CONFIG_HOME="$scratch/config" XDG_CACHE_HOME="$scratch/cache" XDG_DATA_HOME="$scratch/data"
        for test in test.gd probe_test.gd modes_test.gd echo_test.gd echo_ui_test.gd heat_echo.gd motion_test.gd impulse_test.gd impulse_ui_test.gd; do
            "$engine" "${args[@]}" --headless --script "res://$test"
        done
        ;;
    --demo|--probe-demo|--echo-demo|--impulse-demo)
        mode=$1
        shift
        exec "$engine" "${args[@]}" --rendering-driver vulkan "$@" -- "$mode"
        ;;
    --crystal|--echo|--impulse)
        crystal=("$1")
        shift
        if [[ $# -gt 0 && $1 != --* ]]; then
            [[ -f "$1" && -r "$1" ]] || { printf 'Не удаётся открыть %s\n' "$1" >&2; exit 2; }
            crystal+=("$(realpath -- "$1")")
            shift
        fi
        exec "$engine" "${args[@]}" --rendering-driver vulkan "$@" -- "${crystal[@]}"
        ;;
    *) exec "$engine" "${args[@]}" --rendering-driver vulkan "$@" ;;
esac
