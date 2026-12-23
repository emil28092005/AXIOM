# Запуск проектов Godot

В [готовую сборку AXIOM Light](https://github.com/emil28092005/AXIOM/archive/refs/tags/light-linux-2026.12.23.tar.gz) входит `godot`. Это локально собранный Godot 4.8 stable для Linux x86-64 с Vulkan, X11 и Wayland. Это исполняемая версия для игр. Для изменения сцен используйте редактор [Godot](https://godotengine.org/download/archive/4.8-stable/). В каталоге [notices](../notices) сохранены лицензионные уведомления Godot, сторонних библиотек и godot-cpp.

Пусковые скрипты запускают проекты из папок с `project.godot`. Для этого в шаблоне включено открытие проектов и тестов с помощью `--path` и `--script`. Передавайте исполняемому файлу только доверенные проекты и сценарии. Сама сборка не содержит редактора или драйвера OpenGL.

## Изменение в Wayland

При закрытии окна поток событий мог ожидать данные сокета, пока главный поток ожидал его завершения. [Патч](wayland-shutdown.patch) добавляет событие `eventfd` на Linux, ограничивает время ожидания и проверяет маску событий после `poll`. При завершении главный поток будит обработчик и затем завершает обмен с сервером отображения. Изменены только `platform/linuxbsd/wayland/wayland_thread.h` и `.cpp`.

## Пересборка

Возьмите `godot-4.8-stable.tar.xz` из [официального выпуска исходного кода](https://github.com/godotengine/godot/releases/tag/4.8-stable). Используйте отдельную новую папку. Нужны компилятор C++ для Linux, Python, SCons, модуль zstandard при необходимости, tar с xz, patch, GNU binutils и зависимости Godot для Linux. При сборке AXIOM использовались Python 3.13 и SCons 4.11.1.

```bash
JOBS=1 ./build.sh ~/Downloads/godot-4.8-stable.tar.xz /tmp/axiom-engine
cd ../../..
GODOT=/tmp/axiom-engine/godot ./LIGHT --test
```

Сценарий сверяет SHA-256 исходного архива до распаковки. Все флаги сборки перечислены в [build.sh](build.sh). Нативные расширения игр используют API godot-cpp 4.5 стандартной точности. Числа и координаты внутри расчётной библиотеки хранятся с двойной точностью.
