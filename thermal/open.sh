#!/usr/bin/env bash
# Open the Vulkan instrument with the engine shipped in AXIOM, or GODOT.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(dirname "$here")
extra=()
if [[ ${1:-} == --response || ${1:-} == --light || ${1:-} == --triad || ${1:-} == --vacuum || ${1:-} == --isobar ]]; then extra+=("$1"); shift; fi
if [[ ${1:-} == --help ]]; then
    cat <<'HELP'
./AXIOM --light                      Из света. От фотонов до молекулы H₂
./AXIOM --light --game               Три задачи с источниками фотонов
./AXIOM --light FILE                 Повторить опыт из AXL или входного JSON
./AXIOM --triad                      Три атома. Прямое и обратное столкновение
./AXIOM --triad --wave               Волновой пакет и состояния молекулы
./AXIOM --triad --table              Исходы столкновений в зависимости от условий
./AXIOM --triad --game               Три задачи с задержкой между ударами
./AXIOM --triad FILE                 Открыть классическую запись AX3 или квантовую AXW
./AXIOM --vacuum                     Свободное движение 96 H₂ с возможностью вмешаться
./AXIOM --vacuum DIR                 Начать со своих 24 камер
./AXIOM --vacuum FILE.axu            Открыть и продолжить запись
./AXIOM --vacuum --game              Попробовать отделить одну молекулу
./AXIOM --vacuum --paths             Квантовые пути в свободном пространстве
./AXIOM --vacuum --new               Создать образец из зарядов
./AXIOM --isobar                     Плотность при переменном объёме
./AXIOM --isobar --table             Сравнить с таблицей для параводорода
./AXIOM --isobar --new               Выбрать температуру и давление
./AXIOM --isobar DIR/4K.axp          Взять свой образец, также с hot.axp
./AXIOM --isobar DIR/isobar.axn      Повторить расчёт по кадрам или продолжить
./AXIOM --response DIR/isobar.axn    Дать импульс после опыта при заданном давлении
./AXIOM --response                   Движение двух копий при 16,5 K и толчок № 22
./AXIOM --response last.axt          Выбрать тепловой образец или 4K.axp
./AXIOM --response F --molecule 22   Выбрать молекулу нового опыта по номеру
./AXIOM --response FILE.axj          Повторить и продолжить сохранённое движение
./AXIOM --thermal                    Сравнить 12,7 и 16,5 K
./AXIOM --thermal --table            Нейтронный опыт и выбор сетки
./AXIOM --thermal --new              Выбрать условия
./AXIOM --thermal DIR/4K.axp         Взять холодный образец из лаборатории
./AXIOM --thermal DIR/hot.axp        Начать из горячей копии
./AXIOM --thermal DIR/run.csv        Просмотреть собственный опыт
./AXIOM --thermal DIR/continue.axr   Открыть точку продолжения
./AXIOM --thermal --test             Проверить загрузку, выборку и возобновление
HELP
    exit 0
fi
engine=${GODOT:-}
if [[ -z "$engine" ]];then
    for bin in "$root/ports/godot/runtime/godot" godot4 godot;do
        if command -v "$bin" >/dev/null 2>&1;then engine=$bin;break;fi
    done
fi
if [[ -z "$engine" ]];then
    echo "Укажите путь в GODOT или распакуйте AXIOM вместе с папкой runtime." >&2
    exit 2
fi
base="$root/sample"
if [[ ! -d "$base" ]];then base="$root/samples";fi
export AXIOM_ECHO_PROGRAM=${AXIOM_ECHO_PROGRAM:-"$root/ports/godot/play.sh"}
export AXIOM_ISOBAR_PROGRAM=${AXIOM_ISOBAR_PROGRAM:-"$root/bin/axiom-isobar"}
export AXIOM_ISOBAR_HOME="$here/isobar"
export AXIOM_LIGHT_HOME="$root/light"
export AXIOM_TRIAD_HOME="$root/triad"
export AXIOM_VACUUM_HOME="$here/free"
export AXIOM_THERMAL_OPEN="$here/open.sh"
export AXIOM_THERMAL_EXPORTER="$root/layers/glb96.py"
export AXIOM_THERMAL_GALLERY="$root/ports/gallery/open.sh"
export AXIOM_THERMAL_SAMPLE=${AXIOM_THERMAL_SAMPLE:-"$base/layers/free"}
export AXIOM_THERMAL_PROGRAM=${AXIOM_THERMAL_PROGRAM:-"$root/bin/axiom-thermal"}
if [[ ${1:-} == --test ]];then
    scratch=$(mktemp -d)
    trap 'rm -rf -- "$scratch"' EXIT
    export HOME="$scratch" XDG_CONFIG_HOME="$scratch/config" XDG_CACHE_HOME="$scratch/cache" XDG_DATA_HOME="$scratch/data"
    export AXIOM_THERMAL_HOME="$scratch/Опыты AXIOM"
    test_script=res://check.gd
    if [[ ${extra[0]:-} == --response ]];then test_script=res://check_response.gd;fi
    if [[ ${extra[0]:-} == --isobar ]];then test_script="$here/isobar/window.gd";fi
    if [[ ${extra[0]:-} == --vacuum ]];then test_script="$here/free/window.gd";fi
    if [[ ${extra[0]:-} == --light ]];then test_script="$root/light/window.gd";fi
    if [[ ${extra[0]:-} == --triad ]];then test_script="$root/triad/window.gd";fi
    timeout 160 "$engine" --headless --path "$here/view" --script "$test_script" -- "${extra[@]}" --test
    exit
fi
case "${1:-}" in
    --new|--table|--game|--paths|--wave|--charges) extra+=("$1");shift ;;
    --*) ;;
    ?*)
        if [[ ! -e $1 ]];then echo "Не найдено   $1" >&2;exit 2;fi
        extra+=(--file "$(realpath -- "$1")")
        shift
        ;;
esac
if [[ ${1:-} == --molecule ]]; then
    [[ ${2:-} =~ ^([1-9]|[1-8][0-9]|9[0-6])$ ]] || { echo "Нужен номер от 1 до 96" >&2;exit 2; }
    extra+=("--molecule" "$2")
    shift 2
fi
args=(--path "$here/view")
if [[ ${extra[0]:-} == --light ]];then args+=(--script "$root/light/window.gd");fi
if [[ ${extra[0]:-} == --triad ]];then args+=(--script "$root/triad/window.gd");fi
if [[ ${extra[0]:-} == --vacuum ]];then args+=(--script "$here/free/window.gd");fi
if [[ ${extra[0]:-} == --isobar ]];then args+=(--script "$here/isobar/window.gd");fi
if [[ " $* " != *" --headless "* ]];then
    args+=(--rendering-driver vulkan)
    if [[ -n ${WAYLAND_DISPLAY:-} && -z ${DISPLAY:-} && " $* " != *" --display-driver "* ]]; then
        args+=(--display-driver wayland)
    fi
fi
exec "$engine" "${args[@]}" "$@" -- "${extra[@]}"
