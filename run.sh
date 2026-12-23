#!/usr/bin/env bash
set -eu
root=$(cd "$(dirname "$0")" && pwd)
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1
case "${1:-}" in
    --layers|--layers-*|--pack96|--birth96|--study96|--scan96|--drive96|--drive96-*|--shift96|--origin96|--trace96|--trace96-*)
        if [[ ! -x "${AXIOM_LAYERS:-$root/bin/axiom-layers}" ||
              ( -z "${AXIOM_LAYERS:-}" && ! -r "$root/bin/libaxiom96.so" ) ||
              ! -r "${AXIOM_LIBRARY:-$root/bin/libaxiom_matter.so}" ]]; then
            "$root/build.sh" >&2
        fi
        if [[ "$1" == --birth96 ]]; then
            shift
            exec python3 -B "$root/layers/charges.py" "$@"
        fi
        exec "${AXIOM_LAYERS:-$root/bin/axiom-layers}" "$@"
        ;;
    --light|--triad)
        mode="$1"
        shift
        if [[ ${1:-} != --help && ( ! -r "$root/bin/libaxiom_light.so" || ! -r "$root/bin/libaxiom_triad.so" || ! -r "$root/bin/libaxiom_matter.so" ) ]]; then
            "$root/scripts/build-light.sh" >&2
        fi
        exec "$root/thermal/open.sh" "$mode" "$@"
        ;;
    --photons)
        shift
        if [[ ! -r "$root/bin/libaxiom_light.so" || ! -r "$root/bin/libaxiom_triad.so" ]];then "$root/scripts/build-light.sh" --cli >&2;fi
        exec python3 -B "$root/light/experiment.py" "$@"
        ;;
    --recombine)
        shift
        if [[ ! -r "$root/bin/libaxiom_triad.so" || ( ! -r "$root/bin/libaxiom_matter.so" && ${1:-} != --input ) ]];then "$root/scripts/build-light.sh" >&2;fi
        exec python3 -B "$root/triad/motion.py" "$@"
        ;;
    --wave3)
        shift
        exec "$root/triad/wave/run.sh" "$@"
        ;;
    --start) shift; exec "$root/START" "$@" ;;
    --vacuum) shift; exec "$root/thermal/open.sh" --vacuum "$@" ;;
    --vacuum96|--vacuum-birth)
        command=flight
        if [[ $1 == --vacuum-birth ]];then command=birth;fi
        shift
        if [[ ! -r "$root/bin/libaxiom_vacuum.so" ]];then "$root/build.sh" >&2;fi
        exec python3 -B "$root/thermal/free/$command.py" "$@"
        ;;
    --vacuum-paths)
        shift
        if [[ ! -x "$root/bin/axiom-vacuum-paths" ]];then "$root/build.sh" >&2;fi
        exec "$root/bin/axiom-vacuum-paths" "$@"
        ;;
    --isobar) shift; exec "$root/thermal/open.sh" --isobar "$@" ;;
    --medium96)
        shift
        exec python3 -B "$root/thermal/isobar/material.py" "$@"
        ;;
    --echo16) shift; exec "$root/ports/godot/play.sh" --echo16 "$@" ;;
    --isobar96)
        shift
        if [[ ! -x "$root/bin/axiom-isobar" ]];then "$root/build.sh" >&2;fi
        exec "$root/bin/axiom-isobar" "$@"
        ;;
    --response) shift; exec "$root/thermal/open.sh" --response "$@" ;;
    --thermal) shift; exec "$root/thermal/open.sh" "$@" ;;
    --pulse96)
        shift
        if [[ ! -r "$root/bin/libaxiom_response.so" ]];then "$root/build.sh" >&2;fi
        exec python3 -B "$root/thermal/response/pulse96.py" "$@"
        ;;
    --measure96)
        shift
        if [[ ! -x "$root/bin/axiom-thermal" ]];then "$root/build.sh" >&2;fi
        exec "$root/bin/axiom-thermal" "$@"
        ;;
    --live96|--gallery) exec "$root/ports/gallery/open.sh" "$@" ;;
    --export96) shift; exec python3 -B "$root/layers/glb96.py" "$@" ;;
    --check) shift; exec python3 -B "$root/tests/verify.py" "$@" ;;
    --forge|--create|--peaks)
        program=${1#--}
        shift
        if [[ ! -r "$root/bin/libaxiom_matter.so" && -z "${AXIOM_LIBRARY:-}" ]]; then
            "$root/build.sh"
        fi
        exec python3 -B "$root/matter/examples/$program.py" "$@"
        ;;
    --game) shift; exec "$root/ports/godot/play.sh" "$@" ;;
    --impulse) shift; exec "$root/ports/godot/play.sh" --impulse "$@" ;;
    --echo) shift; exec "$root/ports/godot/play.sh" --echo "$@" ;;
    --diffraction) shift; exec "$root/ports/godot/play.sh" --crystal "$@" ;;
esac
for name in axiom kernel hydrogen vibration ensemble axiom-run axiom-ground libaxiom_matter.so; do
    if [[ ! -x "$root/bin/$name" ]]; then
        "$root/build.sh"
        break
    fi
done
exec "$root/bin/axiom" "$@"
