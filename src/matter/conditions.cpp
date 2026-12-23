#include <bit>
#include "window.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>

namespace matter {
void Window::drawWorld(QRect r) {
    int x = r.x(), z = r.right(), w = r.width(), y = r.y();
    int gap = std::clamp((r.height() - 375) / 10, 0, 10);
    bool locked = game.active();
    label(x, y + 11, "Границы", 15, ink, 650);
    right(z, y + 11, fmt(c.box, 2) + " Å", 14, accent, 600);
    int half = (w - 6) / 2;
    for (int i = 0; i < 2; i++) {
        button({x + i * (half + 6), y + 33, half, 31}, i ? "Периодические" : "Стенки",
               locked ? Action{} : Action([this, i] {
                   stop();
                   sim.box(c.box, i, false);
                   refresh();
               }),
               int(c.boundary) == i,
               i ? "Частицы взаимодействуют через противоположные грани" : "Упругие отражения от стенок",
               "walls" + QString::number(i), {}, false, 12);
    }
    y += 72 + gap;
    for (int i = 0; i < 2; i++)
        button({x + i * (half + 6), y, half, 31}, i ? "Расширить 5 %" : "Сжать 5 %",
               locked ? Action{} : Action([this, i] { resizeBox(i ? 1.05 : .95); }), false,
               "Изменить бокс и все расстояния. Работа будет учтена.", "box" + QString::number(i), {}, false,
               12);
    y += 49 + gap;
    row(r, y, "Тепло ванны", fmt(s.heat, 3) + " эВ", gold);
    row(r, y + 23 + gap, "Работа извне", fmt(s.work, 3) + " эВ", ink);
    row(r, y + 46 + gap * 2, "Вириальное давление", fmt(s.pressure_mpa, 1) + " МПа", ink);
    y += 63 + 3 * gap;
    button({x, y, w, 31}, "Связь с ванной   ·   " + fmt(bathTau, light() ? 2 : 1) + " фс",
           locked ? Action{} : Action([this] {
               userNumber("Термостат", "Время релаксации, фс", bathTau, c.step, 1.e6, 2, [this](double tau) {
                   bathTau = tau;
                   if (c.tau > 0)
                       setTarget(c.temperature);
               });
           }),
           false, "Чем больше время релаксации, тем слабее обмен теплом", "tau");
    y += 48 + gap;
    rule(x, y, z, y, border);
    label(x, y + 21, "Отображение", 15, ink, 650);
    y += 41 + gap;
    button(
        {x, y, half, 30}, "Бокс",
        [this] {
            lens.chamber = !lens.chamber;
            refresh();
        },
        lens.chamber, "Показывать грани при отдалении", "chamber");
    button(
        {x + half + 6, y, half, 30}, "Оси",
        [this] {
            showAxes = !showAxes;
            refresh();
        },
        showAxes, "Показывать координатные оси", "axes");
    y += 36 + gap;
    button(
        {x, y, half, 30}, "Скорости",
        [this] {
            showVelocity = !showVelocity;
            refresh();
        },
        showVelocity, "Стрелки скоростей", "velocity");
    button({x + half + 6, y, half, 30}, "Номера", s.count > 96 ? Action{} : Action([this] {
               showTags = !showTags;
               refresh();
           }),
           showTags && s.count <= 96, "Номера доступны до 96 частиц", "tags");
    y += 46 + gap;
    label(x, y, "Радиус сфер", 13, dim, 500);
    right(z, y, fmt(lens.radii, 2) + "×", 13, ink);
    slider(sizeSlider, {x + 6, y + 9, w - 12, 27}, (lens.radii - .45) / 1.05, blue, Size,
           "Влияет только на картинку");
    if (y + 78 < r.bottom()) {
        row(r, y + 58, "Шаг Верле", timeStep(), accent);
        if (y + 100 < r.bottom())
            row(r, y + 83, "Масса частицы", fmt(c.mass, 4) + " а.е.м.", ink);
        if (y + 126 < r.bottom())
            row(r, y + 108, "Расчёт шага", fmt(sim.msPerStep, 3) + " мс", ink);
    }
}
void Window::drawTasks(QRect r) {
    int x = r.x(), w = r.width(), z = r.right(), y = r.y();
    if (game.index < 0) {
        label(x, y + 11, "Задачи", 17, ink, 650);
        right(z, y + 11, QString::number(std::popcount(unsigned(lessonMask & 31))) + " из 5", 13, accent,
              650);
        body({x, y + 39, w, 64}, "Управляйте температурой и временем. Результат определяют измерения частиц.",
             13, dim);
        int h = std::min(67, (r.height() - 106) / 5);
        for (int i = 0; i < 5; i++) {
            int py = y + 96 + i * h;
            QRect rect(x, py, w, h - 8);
            bool done = lessonMask & (1 << i);
            box(rect, rect.contains(mouse) ? tile.lighter(128) : tile, 8, done ? active : border);
            if (done)
                icon(x + 23, rect.center().y(), "check", accent);
            else
                text({x, py, 46, h - 8}, "0" + QString::number(i + 1), 13, blue, 650, Qt::AlignCenter);
            label(x + 46, rect.center().y(), Mission::title(i), 14, ink, 600, w - 78);
            icon(z - 21, rect.center().y(), "play", done ? accent : dim, 15);
            hit(rect, [this, i] { gameStart(i); }, "Начать отдельную задачу", "mission" + QString::number(i));
        }
        return;
    }
    int id = game.index;
    label(x, y + 10, QString("Задача %1 / 5").arg(id + 1), 13, dim, 600);
    button(
        {z - 100, y - 5, 100, 30}, "К списку",
        [this] {
            stop();
            clearGame();
            setTab(2);
        },
        false, "Выйти из задачи, оставив образец", "exit-task");
    label(x, y + 48, Mission::title(id), 18, ink, 650, w);
    body({x, y + 75, w, 91}, game.text(), 14, dim);
    int k = y + 166;
    double f = game.progress(now);
    label(x, k, game.won ? "Выполнено" : "Прогресс", 14, game.won ? accent : ink, 600);
    right(z, k, fmt(100 * f, 0) + " %", 14, accent, 600);
    box({x, k + 20, w, 7}, border, 3);
    if (f > 0)
        box({x, k + 20, std::max(3, int(w * f)), 7}, accent, 3);
    row(r, k + 49,
        light()   ? "Пар H₂"
        : id == 1 ? "В скоплении"
                  : "С порядком",
        light() ? QString::number(s.domains)
                : QString("%1 / %2").arg(id == 1 ? s.largest : s.ordered).arg(s.count),
        ink);
    row(r, k + 73, "Время удержания",
        simtime(std::min(game.hold, Mission::duration(id))) + " / " + simtime(Mission::duration(id)), gold);
    int free = r.bottom() - (k + 95) - 47;
    if (free > 52) {
        box({x, k + 95, w, free}, opacity(active, 120), 9);
        body({x + 12, k + 105, w - 24, free - 14},
             game.won ? "Цель достигнута. Можно продолжить опыт или выбрать следующую задачу."
                      : game.suggestion(),
             free < 79 ? 12 : 13, ink);
    }
    int half = (w - 7) / 2;
    button(
        {x, r.bottom() - 34, half, 34}, "Заново", [this, id] { gameStart(id); }, false,
        "Вернуть начальные условия", "restart-task", "reset");
    if (game.won && id < 4)
        button(
            {x + half + 7, r.bottom() - 34, half, 34}, "Дальше", [this, id] { gameStart(id + 1); }, false,
            "Следующая задача", "next-task", "next", true);
    else
        button(
            {x + half + 7, r.bottom() - 34, half, 34}, "Свободно",
            [this] {
                clearGame();
                setTab(0);
            },
            false, "Продолжить в песочнице", "free");
}
} // namespace matter
