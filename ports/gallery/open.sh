#!/usr/bin/env bash
# Open a GLB recording or create a live 96-molecule world.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
engine=${GODOT:-}
if [[ -z "$engine" ]];then
    for candidate in "$here/../godot/runtime/godot" "$here/../runtime/godot" godot4 godot;do
        if command -v "$candidate" >/dev/null 2>&1;then engine=$candidate;break;fi
    done
fi
if [[ -z "$engine" ]];then
    echo "Нужен Godot 4.8 или 4.5.1. Укажите путь в GODOT." >&2
    exit 2
fi
args=(--path "$here")
if [[ -n ${WAYLAND_DISPLAY:-} && -z ${DISPLAY:-} && " $* " != *" --display-driver "* && " $* " != *" --headless "* ]];then
    args+=(--display-driver wayland)
fi
extra=()
if [[ ${1:-} == --gallery ]];then shift;fi
if [[ ${1:-} == --live96 ]];then
    shift
    extra+=(--live)
    if [[ $# -gt 0 && $1 != --* && -d $1 ]];then
        extra+=(--source "$(realpath -- "$1")")
        shift
    fi
fi
if [[ ${1:-} == --after ]];then
    extra+=(--after)
    shift
fi
if [[ ${1:-} == --pair ]]; then
    [[ ${2:-} =~ ^50(0[1-9]|1[0-2])$ ]] || { echo "Номер пары от 5001 до 5012" >&2;exit 2; }
    extra+=(--pair "$2")
    shift 2
    if [[ ${1:-} == --free ]]; then extra+=(--free);shift;fi
fi
if [[ $# -gt 0 && $1 != --* ]];then
    if [[ ! -f $1 ]];then printf 'Нет такого файла  %s\n' "$1" >&2;exit 2;fi
    case "${1,,}" in
        *.glb) extra+=(--file "$(realpath -- "$1")") ;;
        *.axd) extra+=(--live --restore "$(realpath -- "$1")") ;;
        *) printf 'Нужен файл .glb или .axd\n' >&2;exit 2;;
    esac
    shift
fi
if [[ " $* " == *" --headless "* ]];then
    args=("--path" "$here")
else
    args+=(--rendering-driver vulkan)
fi
if [[ ${1:-} == --test ]];then
    extra+=(--demo-test)
    shift
    args=(--path "$here" --headless)
fi
exec "$engine" "${args[@]}" "$@" -- "${extra[@]}"
