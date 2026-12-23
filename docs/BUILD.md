# Сборка и запуск AXIOM

[На главную](../README.md) · [Управление и результаты](../CHECKPOINT.md) · [Полное руководство](../GUIDE.md)

| Цель | Что нужно скачать | Первая команда в папке проекта |
|---|---|---|
| Увидеть столкновение и пройти три задания | [AXIOM Light для Linux x86-64](https://github.com/emil28092005/AXIOM/archive/refs/tags/light-linux-2026.12.23.tar.gz) | `./LIGHT --game` |
| Повторить расчёт без графики | Исходники `main` или AXIOM Light | `./AXIOM --photons runs/first --input light/data/primary.axl --verify` |
| Изменить и собрать всю лабораторию | Ветку `main` с записями | `JOBS=1 ./build.sh` |

## Готовые окна «Из света» и «Третий атом»

В архиве уже есть исполняемая версия Godot 4.8, физические библиотеки и рассчитанные волновые пакеты. Для этой сборки нужны Linux x86-64 с AVX2, Bash, Python 3.10+, glibc 2.44+, libstdc++ с `GLIBCXX_3.4.32`, zlib и драйвер Vulkan. Для окон нужен сеанс Wayland или X11. Сначала проверьте версию системной библиотеки командой `getconf GNU_LIBC_VERSION`. Для более ранних версий glibc используйте [локальную сборку](#локальная-сборка).

```bash
curl -fL 'https://github.com/emil28092005/AXIOM/archive/refs/tags/light-linux-2026.12.23.tar.gz' -o AXIOM-Light.tar.gz
mkdir AXIOM-Light
tar -xzf AXIOM-Light.tar.gz --strip-components=1 -C AXIOM-Light
cd AXIOM-Light
sha256sum --check --quiet SHA256SUMS
./LIGHT
```

Архив соответствует тегу [`light-linux-2026.12.23`](https://github.com/emil28092005/AXIOM/tree/light-linux-2026.12.23). Вместо скачивания архива можно выполнить `git clone --depth 1 --branch light-linux-2026.12.23 https://github.com/emil28092005/AXIOM.git AXIOM-Light`. Тег содержит файлы готового приложения. Все остальные модули и исходники для сборки лежат в `main`.

Клавиши **1**, **2**, **3** меняют порядок столкновения. Для карты исходов откройте `./AXIOM --triad --table`. Команда `./AXIOM --triad --wave` воспроизводит запись готового расчёта. Запуск `./AXIOM --wave3` с каталогом результата и параметрами выполняет новый расчёт на GPU и может надолго загрузить видеокарту.

## Локальная сборка

Полную копию с историями экспериментов получите так.

```bash
git clone --depth 1 --branch main https://github.com/emil28092005/AXIOM.git
cd AXIOM
```

Для двух опытов с тремя атомами можно ограничить объём скачивания. Следующие команды заменяют предыдущий блок.

```bash
git clone --depth 1 --filter=blob:none --sparse --branch main https://github.com/emil28092005/AXIOM.git
cd AXIOM
git sparse-checkout set bin scripts light triad matter thermal/view analysis layers rattle notices
```

### Консоль без Godot, Qt и Vulkan

Нужны Linux x86-64, Bash, Python 3.10+, `rustc` с поддержкой Rust 2021 и системный компоновщик. Для проверки через поставленные программы Rattle нужен процессор с AVX2. Две библиотеки Rust собираются в `bin/`. Скрипт запуска делает это автоматически при первом вызове `--photons`.

```bash
./scripts/build-light.sh --cli
./AXIOM --photons runs/first --input light/data/primary.axl --verify --glb --xyz
python3 -B light/audit_light.py runs/first
./AXIOM --recombine --input runs/first/shot.ax3 --reverse --verify
```

При повторном запуске выберите новый каталог. Аудитор должен показать `12` фотонов, `12` событий, `48` четырёхвекторов, `1001` кадр и канал `12`. В каталоге опыта появятся журнал `vertices.csv`, траектория `shot.ax3`, координаты `nuclei.xyz` и анимация `shot.glb`.

### Два окна из исходников

Дополнительно нужны CMake 3.22+, компиляторы C и C++20, Godot с Vulkan. Проверено с Godot 4.8. Скрипт ищет `godot4` или `godot` в `PATH`. Другой путь задаётся через `export GODOT=/абсолютный/путь/к/godot`. Команда без `--cli` собирает также `libaxiom_matter.so`. По умолчанию сборка идёт в один поток.

```bash
./scripts/build-light.sh
./LIGHT
./AXIOM --triad --wave
```

Для проверки без графического сеанса выполните следующие команды после сборки. Две последние используют Godot в режиме `--headless`.

```bash
python3 -B light/test_light.py -v
python3 -B triad/test_triad.py -v
./LIGHT --test
./AXIOM --triad --test
```

Проверка `test_fine_cc_pvtz` в этой версии пропускается. В [записях](../triad/results/wave.csv) есть 17 запусков cc-pVDZ и 9 запусков cc-pVTZ. Контроль на сетке 2048 × 2048 для cc-pVTZ не проводился. Для этих тестов повторный расчёт на GPU не нужен.

## Полная лаборатория

Нужна полная копия `main`. Если вы использовали выборочную загрузку, выполните `git sparse-checkout disable`. Для сборки нужны Linux x86-64 с AVX2, CMake 3.22+, C11 и C++20, Qt 6 Widgets, заголовки и загрузчик Vulkan, `glslangValidator`, `xxd`, zlib с заголовками, Python 3.10+ и `rustc` с поддержкой Rust 2024. Для встроенного tblite нужны библиотеки GNU Fortran и OpenBLAS. Проверьте вывод `ldd vendor/tblite/libtblite.so.0`. Если в системе доступен `libopenblas.so` вместо `libopenblaso.so.0`, см. [пересборку tblite](../vendor/tblite/README.md).

```bash
JOBS=1 ./build.sh
./AXIOM
```

Сценарий запускает CTest и после успешных проверок копирует библиотеки и программы в `bin/`. Нужен рабочий Vulkan с вычислительной очередью, для отдельного решателя волнового пакета требуется `shaderFloat64`. Параметр `JOBS` ограничивает параллельную компиляцию. На нагрузку видеокарты он не влияет.

### Расширения Godot для полной лаборатории

После основной сборки установите SCons. Нативные расширения используют одинаковый профиль `godot-cpp` стандартной точности. Первая команда сборки создаёт эту библиотеку. Следующие переиспользуют её.

```bash
git clone --depth 1 --branch godot-4.5-stable https://github.com/godotengine/godot-cpp.git .build/godot-cpp
bindings="$PWD/.build/godot-cpp"
JOBS=1 ./thermal/view/build.sh "$bindings"
AXIOM_SKIP_BINDINGS=1 ./ports/gallery/build.sh "$bindings"
AXIOM_SKIP_BINDINGS=1 ./ports/godot/build.sh "$bindings"
./START
```

Откройте `./AXIOM --vacuum --game` для удара по капле или `./AXIOM --live96 --pair 5011` для сравнения двух укладок. Сборка исполняемой версии Godot с патчем завершения Wayland описана [отдельно](../ports/godot/runtime/README.md).

### Собрать собственный комплект AXIOM Light

После полной сборки, включая расширения Godot, положите собранный по [инструкции](../ports/godot/runtime/README.md) исполняемый файл в `ports/godot/runtime/godot`. Запустите из корня Git-репозитория следующие команды. Укажите новый каталог назначения.

```bash
./scripts/package-light.sh .build/AXIOM-Light
cd .build/AXIOM-Light
sha256sum --check --quiet SHA256SUMS
./LIGHT --test
./AXIOM --triad --test
```

### Сторонние компоненты

* [Rattle](../notices/NOTICE) и [уведомления](../notices/) сопровождают десять программ `bin/*-rt`. В [руководстве по сборке Rattle](../GUIDE.md#сборка-ядра-rattle-с-нуля) указаны ревизия компилятора и режим `--unproved`.
* [tblite 0.8.0](../vendor/tblite/README.md) поставляется с исходным архивом, заголовками, библиотекой и лицензиями.
* Для окон используются [Godot](../ports/godot/notices/GODOT-LICENSE.txt), его [сторонние библиотеки](../ports/godot/notices/GODOT-THIRD-PARTY.txt) и [godot-cpp](../ports/godot/GODOT-CPP-LICENSE.md). Эти уведомления относятся к соответствующим компонентам.
