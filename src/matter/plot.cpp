#include "window.hpp"
#include "style.hpp"
#include <QLinearGradient>
#include <cmath>

namespace matter {
int Window::indexFor(int x) const {
    const auto &h = sim.film.history;
    if (h.size() <= 1)
        return 0;
    double f = std::clamp((x - timeline.x()) / double(timeline.width() - 1), 0., 1.);
    double t = h.front().s.time + f * (h.back().s.time - h.front().s.time);
    if (h.back().s.time == h.front().s.time)
        return qRound((h.size() - 1) * f);
    auto it = std::lower_bound(h.begin(), h.end(), t, [](const Moment &a, double t) { return a.s.time < t; });
    if (it == h.begin())
        return 0;
    if (it == h.end())
        return sim.size() - 1;
    return int(it - h.begin()) - (t - (it - 1)->s.time < it->s.time - t ? 1 : 0);
}
void Window::drawPlot() {
    int y = height() - bottom, w = view.width(), a = 18;
    bool small = w < 842;
    rule(0, y, w, y, border);
    int h = 34;
    int x = a, cy = y + 12;
    bool running = playing || replaying;
    button(
        {x, cy, 99, h}, running ? "Пауза" : "Пуск",
        [this] {
            if (playing || replaying)
                pause();
            else
                beginLive();
        },
        false, "Продолжить расчёт с текущего состояния   [Пробел]", "play", running ? "pause" : "play", true);
    x += 106;
    button({x, cy, 39, h}, "", [this] { one(); }, false, "Один физический шаг   [→]", "step", "next");
    x += 46;
    button(
        {x, cy, 39, h}, "", [this] { reset(); }, false, "Вернуться в начало опыта   [Home]", "reset",
        "reset");
    x += 46;
    button(
        {x, cy, 81, h}, speed == 4 ? "Макс ▾" : QString::number(speedTicks()) + "×  ▾",
        [this, x, cy] { speedMenu({x, cy}); }, false, "Верхняя граница числа шагов между кадрами", "speed");
    x += 88;
    bool canReplay = sim.size() > 1 && !game.active();
    button({x, cy, small ? 39 : 107, h}, small ? "" : "Повтор",
           canReplay ? Action([this] { replay(); }) : Action{}, replaying,
           "Проиграть записанные состояния с начала   [P]", "replay", "replay");
    x += small ? 46 : 114;
    if (w > 907 && sim.previous && !game.active()) {
        button(
            {x, cy, 99, h}, "Ветка", [this] { compare(); }, false,
            "Поменять текущую и предыдущую траектории   [B]", "branch");
        x += 106;
    }
    int boxW = small ? 125 : 152;
    QString topic =
        QStringList{"Температура", "Энергия", light() ? "Пары H₂" : "Порядок", "Скопление"}[chart];
    button(
        {w - a - boxW, cy, boxW, h}, topic + "  ▾", [this, w, cy, boxW] { graphMenu({w - boxW - 17, cy}); },
        false, "Вертикальная ось графика", "graph", {}, false, small ? 12 : 13);
    int rightEdge = w - a - boxW - 18;
    right(rightEdge, cy + 17, simtime(s.time), 17, ink, 600, rightEdge - x);
    int labelW = QFontMetrics(typeface(17, 600)).horizontalAdvance(simtime(s.time));
    if (rightEdge - x - labelW > 95)
        right(rightEdge - labelW - 18, cy + 17, "t", 14, dim);
    const auto &list = sim.film.history;
    auto value = [this](const Moment &p) {
        if (chart == 1)
            return p.s.kinetic + p.s.potential;
        if (chart == 2)
            return light() ? double(p.s.domains) : (p.s.count ? 100. * p.s.ordered / p.s.count : 0.);
        if (chart == 3)
            return double(p.s.largest);
        return p.s.temperature;
    };
    double low = value(list.front()), high = low;
    for (auto &v : list) {
        low = std::min(low, value(v));
        high = std::max(high, value(v));
        if (chart == 0 && v.tau > 0)
            high = std::max(high, v.target);
    }
    if (chart != 1)
        low = 0;
    if (chart == 2)
        high = light() ? 4 : 100;
    if (high - low < 1.e-7)
        high = low + 1.;
    timeline = {a + 62, cy + h + 15, w - 2 * a - 71, height() - (cy + h + 15) - 29};
    auto px = [&](int i) {
        double range = list.back().s.time - list.front().s.time;
        double f = range > 0 ? (list[i].s.time - list.front().s.time) / range
                             : double(i) / std::max(1, sim.size() - 1);
        return timeline.left() + f * (timeline.width() - 1);
    };
    auto py = [&](double v) {
        return timeline.bottom() - (timeline.height() - 1) * std::clamp((v - low) / (high - low), 0., 1.);
    };
    QString suffix = QStringList{" K", " эВ", light() ? "" : " %", ""}[chart];
    auto number = [&](double q) {
        QString v =
            std::abs(q) > 10000 ? QString::number(q, 'g', 3) : fmt(q, chart == 1 && std::abs(q) < 10 ? 2 : 0);
        return v + suffix;
    };
    for (int k = 0; k < 3; k++) {
        int y1 = timeline.top() + qRound(k * .5 * (timeline.height() - 1));
        rule(timeline.x(), y1, timeline.right(), y1, border);
    }
    right(timeline.left() - 10, timeline.top() + 3, number(high), 11, dim, 500, 67);
    right(timeline.left() - 10, timeline.bottom() - 3, number(low), 11, dim, 500, 67);
    int cy2 = timeline.bottom() + 15;
    label(timeline.left(), cy2, simtime(list.front().s.time), 11, soft);
    right(timeline.right(), cy2, simtime(list.back().s.time), 11, soft, 500);
    QColor pen = chart == 1 ? blue : chart == 2 ? gold : accent;
    auto drawLine = [&](bool target) {
        QPainterPath path;
        for (int i = 0; i < sim.size(); i++) {
            auto &v = list[i];
            double t = target ? v.target : value(v);
            QPointF pt(px(i), py(t));
            if (!i || (target && (!v.tau || !list[i - 1].tau)))
                path.moveTo(pt);
            else {
                if (target)
                    path.lineTo(pt.x(), py(list[i - 1].target));
                path.lineTo(pt);
            }
        }
        p->setPen(QPen(target ? opacity(gold, 185) : pen, target ? 1.2 : 1.55,
                       target ? Qt::DashLine : Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(Qt::NoBrush);
        p->drawPath(path);
        if (!target) {
            path.lineTo(px(sim.size() - 1), timeline.bottom());
            path.lineTo(px(0), timeline.bottom());
            path.closeSubpath();
            QLinearGradient g(0, timeline.y(), 0, timeline.bottom());
            g.setColorAt(0, opacity(pen, 65));
            g.setColorAt(1, opacity(pen, 7));
            p->fillPath(path, g);
        }
    };
    if (sim.size() > 1) {
        if (chart == 0)
            drawLine(true);
        drawLine(false);
    }
    int index = sim.film.index, xx = qRound(px(index)), yy = qRound(py(value(sim.at())));
    if (index + 1 < sim.size()) {
        p->fillRect(QRect(xx, timeline.y(), timeline.right() - xx, timeline.height()), opacity(bg, 112));
    }
    rule(xx, timeline.top() - 4, xx, timeline.bottom() + 4, ink, 1.3);
    dot(xx, yy, 5, ink);
    dot(xx, yy, 3, pen);
    if (!game.active()) {
        if (timeline.contains(mouse) && sim.size() > 1) {
            auto &v = list[indexFor(mouse.x())];
            rule(mouse.x(), timeline.top(), mouse.x(), timeline.bottom(), soft);
            int center = std::clamp(mouse.x(), timeline.left() + 165, timeline.right() - 165);
            text({center - 142, cy2 - 11, 284, 22}, simtime(v.s.time) + "   ·   " + number(value(v)), 12, ink,
                 550, Qt::AlignCenter);
        } else {
            QString hint = sim.size() == 1
                               ? "Запись начнётся при пуске"
                               : "Кадр " + QString::number(index + 1) + " / " + QString::number(sim.size()) +
                                     "    ·    Перетащите для перемотки";
            text({timeline.left() + 95, cy2 - 11, timeline.width() - 190, 22}, hint, 11, soft, 450,
                 Qt::AlignCenter);
        }
        hit(
            timeline.adjusted(-5, -6, 5, 6),
            [this] {
                stop();
                drag = Timeline;
                dragTo(mouse);
            },
            "Перемотка. Пуск продолжит расчёт с выбранного кадра.", "timeline");
    }
}
void Window::drawToast() {
    int w = std::min(view.width() - 50, QFontMetrics(typeface(13, 550)).horizontalAdvance(notice) + 42);
    QRect r((view.width() - w) / 2, view.y() + 111, w, 38);
    box(r, QColor("#11202f"), 10, toastType ? rose : active.lighter(155));
    text(r.adjusted(14, 0, -14, 0), notice, 13, toastType ? rose : ink, 550, Qt::AlignCenter);
}
void Window::drawHelp() {
    controls.clear();
    p->fillRect(rect(), QColor(3, 8, 16, 197));
    int w = std::min(width() - 98, 920), h = std::min(height() - 75, 650);
    QRect card((width() - w) / 2, (height() - h) / 2, w, h);
    box(card, panel, 16, border);
    int x = card.x() + 36, y = card.y() + 40, col = (w - 108) / 2;
    label(x, y, "Материя    /    Справка", 22, ink, 650);
    button(
        {card.right() - 135, card.y() + 23, 108, 34}, "Закрыть", [this] { toggleHelp(); }, false,
        "Закрыть   [Esc]", "dismiss");
    rule(x, y + 36, card.right() - 36, y + 36, border);
    auto section = [&](int colId, int j, QString title, QString txt) {
        int left = x + colId * (col + 36), top = y + 70 + j * ((h - 143) / 4);
        label(left, top, title, 15, accent, 650);
        body({left, top + 18, col, (h - 143) / 4 - 14}, txt, 13, dim);
    };
    section(0, 0, "Сцена",
            "Тяните мышью для поворота. Колесо меняет масштаб, правая кнопка сдвигает вид. Щелчок выбирает "
            "частицу. F меняет центр.");
    section(0, 1, "Время",
            "Пробел запускает расчёт, → делает шаг. P проигрывает запись. Потяните график и нажмите Пуск для "
            "новой ветки. B меняет ветки.");
    section(0, 2, "Инструменты",
            "Выберите кисть и проведите по частицам. Правой кнопкой можно вращать сцену с кистью. Shift и "
            "колесо меняют радиус. Esc вернёт обзор.");
    section(0, 3, "Дисплей",
            "1, 2, 3 меняют вид, C меняет цвет, X делает срез. R вращает сцену. В изоляции (T) обмен теплом "
            "с ванной отключён.");
    section(1, 0, "Что рассчитывается",
            "Классическая динамика ядер. Ar использует потенциал Леннарда — Джонса, Si и mW — угловые "
            "взаимодействия. Одна частица mW представляет H₂O.");
    section(1, 1, "Водород",
            "Две кривые H₂ получены из FCI/cc-pVQZ. Многоатомный спиновый гамильтониан для 3–8 атомов "
            "приближённый. При захвате важен отвод энергии.");
    section(1, 2, "Структура",
            "Цвета порядка вычисляются по соседям. Для Ar используется q₆, для Si и воды — q₃. Это локальные "
            "признаки, границы фаз по ним условны.");
    section(1, 3, "Связи и поверхность",
            "Линии показывают близкие контакты или пары водорода. Оболочка строится по сглаженной плотности "
            "центров частиц. Эти слои не входят в уравнения движения.");
    label(x, card.bottom() - 28,
          "0  Захват электрона     Q  Кластер H₂     N  Сцена     E  Опыты     Ctrl+S  Сохранить     Ctrl+O  "
          "Открыть     5  Лаборатория",
          13, soft, 550);
}
} // namespace matter
