"""Check the supplied application in place without CMake, network or installation."""
from pathlib import Path
import argparse
import os
import subprocess
import shutil
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
env = dict(os.environ, AXIOM_RUNNER=str(root/'run.sh'),
           AXIOM_LIBRARY=str(root/'bin/libaxiom_matter.so'), QT_QPA_PLATFORM='offscreen',
           QT_SCALE_FACTOR='1', AXIOM_EXPERIMENT=str(root/'sample/matter/connected'),
           AXIOM_MOTION=str(root/'sample/matter/connected/material/expanded.axq'))
env.update(AXIOM_RESPONSE_LIBRARY=str(root/'bin/libaxiom_response.so'),
           AXIOM_VACUUM_LIBRARY=str(root/'bin/libaxiom_vacuum.so'),
           AXIOM_96_LIBRARY=str(root/'bin/libaxiom96.so'),
           AXIOM_LAYERS=str(root/'bin/axiom-layers'), AXIOM_DETECTOR=str(root/'bin/detector-rt'),
           AXIOM_SAMPLE_ROOT=str(root/'sample'))
env.pop('QT_SCREEN_SCALE_FACTORS', None)


def run(label, *cmd):
    print(f'  ·  {label}', flush=True)
    job = subprocess.run(cmd, cwd=root, env=env, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT, text=True, errors='replace')
    if job.returncode or 'SCRIPT ERROR:' in job.stdout or '\nERROR:' in job.stdout:
        print(job.stdout[-5000:], file=sys.stderr)
        raise SystemExit(f'Проверка не прошла ({label}), код {job.returncode}')


def main():
    parser = argparse.ArgumentParser(description='Проверка AXIOM без пересборки')
    parser.add_argument('--core', action='store_true', help='Только библиотека и файлы экспериментов')
    args = parser.parse_args()
    py = [sys.executable, '-B']
    launch = root/'run.sh'
    run('Ядра и электроны, 42 цепочки под давлением, эхо', *py, 'tests/chain.py')
    run('Восемь ячеек и итоговый образец', *py, 'matter/examples/audit.py', 'sample/matter/connected')
    run('Траектория нагрева и повторная сборка', *py, 'tests/recast.py')
    run('Три удара в Godot, 363 измерения', *py, 'tests/impulse.py')
    run('Переход из игры обратно к образцу при 4,2 K', *py, 'tests/feedback.py')
    run('Слои, 96 молекул и 12 серий измерений объёма', *py, 'layers/verify96.py')
    run('Одинаковые 192 пары зарядов, два режима поля и 256 срезов', *py, 'layers/test_pair.py')
    run('Пара 5011, два сдвига, два варианта охлаждения и 481 кадр', *py, 'layers/test_5011.py')
    run('Происхождение 96 H₂ и сверка движения ядер с XYZ', *py, 'layers/test_trace.py')
    run('Сдвиг, баланс энергии и передача координат в квантовую модель', *py, 'layers/test_slip.py')
    run('Изменяемый объём, вириал и перенос в «Отклик»', *py, 'thermal/isobar/test_isobar.py')
    run('Нагрев, измерения, возобновление и перенос в GLB', *py, 'thermal/test_thermal.py')
    run('Две копии, работа импульса, обратная загрузка AXJ и GLB', *py, 'thermal/response/test_response.py')
    run('Непериодический образец, квантовые пути и экспорт GLB', *py, 'thermal/free/test_vacuum.py')
    if not args.core:
        if (root/'bin/libaxiom_vacuum.so').read_bytes() != (root/'thermal/view/native/libaxiom_vacuum.so').read_bytes():
            raise SystemExit('Модуль вакуума и командная строка используют разные сборки')
        if (root/'bin/libaxiom_response.so').read_bytes() != (root/'thermal/view/native/libaxiom_response.so').read_bytes():
            raise SystemExit('Модуль динамики и командная строка используют разные сборки')
        if (root/'bin/libaxiom_matter.so').read_bytes() != (root/'ports/godot/project/bin/libaxiom_matter.so').read_bytes():
            raise SystemExit('Лаборатория и игры используют разные сборки библиотеки')
        run('Дифракция на Rattle и C++', launch, '--peaks', 'sample/matter/connected', '--verify')
        run('Детектор для 96 центров на Rattle', *py, 'layers/detector/test.py', 'bin/detector-rt')
        run('Проверка 65 точек на 256 срезах', *py, 'layers/scan96.py',
            'sample/layers/shift-150/4K.axp', '--verify')
        run('Четыре образца в Vulkan, пути и дифракция', launch, '--layers-test')
        run('Захват электронов и движение ядер в Vulkan', launch, '--trace96-test')
        run('Сдвиг, пауза, отмена и повтор записей в Vulkan', launch, '--drive96-test')
        run('Автоматический расчёт и воспроизведение в Vulkan', launch, '--auto-test')
        with tempfile.TemporaryDirectory() as work:
            run('Управление движением и сохранение в Vulkan', launch, '--motion-demo', work)
            if (Path(work)/'new.axq').read_bytes() != (root/'sample/matter/recast/input.axq').read_bytes():
                raise SystemExit('Состояния лаборатории и SDK различаются')
        run('Два толчка, пауза, продолжение и копия без воздействия', launch, '--response', '--test')
        run('Панель запуска, файлы и 12 исходных состояний', launch, '--start', '--test')
        run('Выборка при заданном давлении и возобновление', launch, '--isobar', '--test')
        run('Вакуум, сохранение, три задания и 12 288 точек', launch, '--vacuum', '--test')
        run('Семь тепловых опытов и свой образец в Godot', launch, '--thermal', '--test')
        run('Четыре игры и расширение Godot', launch, '--game', '--test')
        engines = [root/'ports/godot/runtime/godot', root.parent/'Transfer/runtime/godot', 'godot4', 'godot']
        engine = env.get('GODOT') or next((p for p in engines if shutil.which(str(p))), None)
        if not engine:
            raise SystemExit('Для проверки эха в игре нужен Godot')
        with tempfile.TemporaryDirectory() as work:
            env.update(HOME=work, XDG_CONFIG_HOME=work+'/config',
                       XDG_CACHE_HOME=work+'/cache', XDG_DATA_HOME=work+'/data')
            run('Импорт 3D, проверка координат и дорожек анимации', *py,
                'layers/test_glb.py', '--godot', engine)
            run('Семь сцен 3D и две цели в игре «Свой сдвиг»', launch, '--gallery', '--test')
            run('27 образцов и 6 912 квантовых срезов в Godot', engine,
                '--headless', '--path', 'ports/gallery', '--script', 'res://check_series.gd',
                '--', '--all')
            run('Перемещение всех 96 молекул в Godot, сохранение и откат', engine,
                '--headless', '--path', 'ports/gallery', '--script', 'res://check_live.gd',
                '--', Path(work)/'Godot 96', root/'sample/layers')
            run('Четыре среды в эхо при 16 K', engine, '--headless', '--path',
                'ports/godot/project', '--script', 'res://heat_echo.gd',
                '--', '--input', root/'ports/godot/project/heat.axv')
            run('Перенос восьми образцов по 96 H₂ в Godot и проверка эха', engine,
                '--headless', '--path', 'ports/godot/project', '--script',
                root/'tests/layer_echo.gd', '--', root/'sample/layers')
    print('Проверки библиотеки и данных пройдены.' if args.core else 'Проверки готовой сборки AXIOM пройдены.')


if __name__ == '__main__':
    main()
