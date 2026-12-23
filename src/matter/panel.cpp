#include "window.hpp"
#include "style.hpp"
#include <QLinearGradient>
#include <QFontMetrics>
#include <numeric>
#include <cmath>

namespace matter {
void Window::drawPanel() {
    int left = view.width();
    int x = left + 20, w = side - 40, z = x + w;
    p->fillRect(left, top, side, height() - top, panel);
    rule(left, top, left, height(), border);
    int tw = (w - 10) / 3;
    for (int i = 0; i < 3; i++) {
        button(
            {x + i * (tw + 5), top + 16, tw, 34}, QStringList{"Состояние", "Среда", "Задачи"}[i],
            [this, i] { setTab(i); }, sub == i,
            QStringList{"Структура и измерения", "Границы, камера и инструменты",
                        "Пять игровых испытаний"}[i],
            "tab" + QString::number(i), {}, false, 13);
    }
    int y = top + 81;
    label(x, y, "Температура", 15, ink, 650);
    button(
        {z - 131, y - 15, 131, 31}, c.tau ? "Термостат" : "Изоляция", [this] { setIsolated(c.tau > 0); },
        c.tau > 0,
        c.tau ? "Отключить обмен теплом. Сохранится текущая скорость частиц   [T]"
              : "Вернуть термостат   [T]",
        "bath", c.tau ? "check" : QString(), false, 13);
    int tempPx = s.temperature > 9999 ? 24 : 29;
    int digits = s.temperature < 1000 ? 1 : 0;
    label(x, y + 43, fmt(s.temperature, digits) + " K", tempPx, ink, 620, w - 128);
    QRect target(z - 125, y + 25, 125, 36);
    if (target.contains(mouse))
        box(target, tile);
    right(z - 6, y + 44, "Цель  " + fmt(c.temperature, c.temperature < 1 ? 1 : 0) + " K", 14,
          c.tau ? accent : soft, 600, 122);
    hit(
        target,
        [this] {
            userNumber("Термостат", "Заданная температура, K", c.temperature, 0, m.maximum, 1,
                       [this](double v) { setTarget(v); });
        },
        "Задать температуру числом", "target");
    int yy = y + 83;
    temperatureSlider = {x + 6, yy - 12, w - 12, 25};
    int a = temperatureSlider.left(), b = temperatureSlider.right();
    QLinearGradient colors(a, 0, b, 0);
    colors.setColorAt(0, blue);
    colors.setColorAt(.29, accent);
    colors.setColorAt(.62, gold);
    colors.setColorAt(1, rose);
    p->setPen(QPen(QBrush(colors), 5, Qt::SolidLine, Qt::RoundCap));
    p->setOpacity(c.tau ? .94 : .43);
    p->drawLine(a, yy, b, yy);
    p->setOpacity(1);
    auto place = [&](double v) { return a + int(std::sqrt(std::clamp(v / m.maximum, 0., 1.)) * (b - a)); };
    int goal = place(c.temperature), actual = place(s.temperature);
    rule(actual, yy - 7, actual, yy + 7, ink, 2);
    dot(goal, yy, 8, panel);
    dot(goal, yy, 6.8, c.tau ? ink : soft);
    dot(goal, yy, 3, panel);
    hit(
        temperatureSlider.adjusted(-6, -3, 6, 3),
        [this] {
            drag = Temperature;
            dragTo(mouse);
        },
        "Термостат меняет скорости постепенно. Черта отмечает текущее значение.", "thermometer");
    std::array<int, 4> levels = std::array<std::array<int, 4>, 4>{{{22, 65, 88, 265},
                                                                   {170, 300, 365, 1000},
                                                                   {300, 1200, 1900, 3000},
                                                                   {30, 300, 1500, 6000}}}[c.material];
    if (game.active() && game.index == 4)
        levels[0] = 34;
    int bw = (w - 15) / 4;
    for (int i = 0; i < 4; i++) {
        int v = levels[i];
        button(
            {x + i * (bw + 5), yy + 20, bw, 30}, QString::number(v) + " K", [this, v] { setTarget(v); },
            c.tau > 0 && std::abs(v - c.temperature) < .49, "Изменить целевую температуру",
            "degree" + QString::number(v), {}, false, 12);
    }
    rule(x, yy + 68, z, yy + 68, border);
    QRect body(x, yy + 83, w, height() - yy - 124);
    if (sub == 0)
        drawState(body);
    else if (sub == 1)
        drawWorld(body);
    else
        drawTasks(body);
    rule(x, height() - 36, z, height() - 36, border);
    QString gpu = display.gpu.name;
    gpu.remove("NVIDIA GeForce ");
    gpu.remove("AMD Radeon ");
    label(x, height() - 18, "Vulkan   /   " + gpu, 11, soft, 500, w - 85);
    right(z, height() - 18, "AXIOM  1.0", 11, soft, 550, 83);
}
void Window::drawState(QRect r) {
    int x = r.left(), z = r.right(), w = r.width(), y = r.y();
    bool h = light(), compact = r.height() < 438;
    label(x, y + 11, h ? "Связанные пары" : "Структура", 16, ink, 650);
    right(z, y + 11, phase(), 13, accent, 600, w - 135);
    int bh = 12;
    int packs = h ? int(s.dense) : int(s.ordered);
    int bright = s.count ? int(double(packs) * w / s.count) : 0;
    int dense = s.count ? int(double(s.dense) * w / s.count) : 0;
    box({x, y + 36, w, bh}, s.count ? blue : border, 5);
    p->save();
    QPainterPath clip;
    clip.addRoundedRect(QRectF(x, y + 36, w, bh), 5, 5);
    p->setClipPath(clip);
    p->fillRect(x, y + 36, dense, bh, accent);
    if (!h)
        p->fillRect(x, y + 36, bright, bh, gold);
    p->restore();
    if (bright > 1 && bright < w - 1)
        rule(x + bright, y + 36, x + bright, y + 47, panel, 1.8);
    if (dense > 1 && dense < w - 1)
        rule(x + dense, y + 36, x + dense, y + 47, panel, 1.8);
    auto legend = [&](int py, QColor color, QString name, int n) {
        dot(x + 5, py, 4.7, color);
        label(x + 19, py, name, 13, dim, 480, w - 95);
        right(z - 64, py, QString::number(n), 13, ink, 550, 52);
        right(z, py,
              s.count ? (n && n * 200 < s.count ? QString("< 1") : fmt(100. * n / s.count, 0)) + " %" : "—",
              13, color, 650, 57);
    };
    int step = compact ? 23 : 27;
    if (h) {
        legend(y + 70, accent, "В молекулах", s.dense);
        legend(y + 70 + step, blue, "Свободные атомы", s.count - s.dense);
    } else {
        legend(y + 70, gold, "С локальным порядком", s.ordered);
        legend(y + 70 + step, accent, "Плотное окружение", s.dense - s.ordered);
        legend(y + 70 + 2 * step, blue, "Мало соседей", s.count - s.dense);
    }
    int end = y + 70 + (h ? 1 : 2) * step + (compact ? 18 : 22);
    rule(x, end, z, end, border);
    if (selected() >= 0) {
        drawSelection(QRect(x, end + 10, w, r.bottom() - end - 10));
        return;
    }
    if (h) {
        int space = std::clamp((r.bottom() - end - 110) / 5, 22, 34);
        label(x, end + 24, "Пара", 13, dim, 500);
        right(z - 85, end + 24, "Длина", 13, dim, 500, 78);
        right(z, end + 24, "⟨Pₛ⟩", 13, dim, 500, 70);
        int n = 0;
        for (auto &pair : now.pairs)
            if (pair.bound) {
                int yy = end + 22 + (n + 1) * space;
                QRect line(x, yy - space / 2, w, space - 1);
                if (line.contains(mouse))
                    box(line, tile, 4);
                QString a = species(true);
                label(x, yy, a + QString::number(pair.first) + "   —   " + a + QString::number(pair.second),
                      14, ink, 600, 115);
                right(z - 85, yy, fmt(pair.distance, 3) + " Å", 13, ink, 500, 78);
                right(z, yy, fmt(pair.singlet, 3), 13, accent, 600, 70);
                hit(line, [this, pair] { mark(pair.first); }, "Выделить первый атом пары");
                n++;
            }
        if (!n)
            body({x, end + 52, w, 67}, "Пока нет коротких синглетных пар. Дайте атомам сблизиться.", 13, dim);
        int yy = end + 34 + space * std::max(3, n);
        rule(x, yy, z, yy, border);
        row(r, yy + 22, "Энергия U", fmt(s.potential, 3) + " эВ", ink);
        row(r, yy + 48, "От термостата", fmt(s.heat, 3) + " эВ", gold);
        if (s.domains >= 2 && s.domains * 2 == s.count && c.mass == m.mass && !game.active()) {
            int pos = std::min(r.bottom() - 41, yy + 76);
            button(
                {x, pos, w, 36}, "Кластер параводорода   →", [this] { startGround(); }, true,
                "Рассчитать основное состояние молекул при 0 K   [Q]", "ground");
        } else if (yy + 122 < r.bottom())
            body({x, yy + 71, w, 56},
                 "Электронная модель H₂ и приближение минимального спина для группы атомов.", 12, dim);
        return;
    }
    int yy = end + 22;
    row(r, yy, "Крупнейшая группа", QString::number(s.largest) + " / " + QString::number(s.count), ink);
    row(r, yy + step, "Число соседей", fmt(s.coordination, 2), ink);
    row(r, yy + 2 * step, "Энергия U / частицу", s.count ? fmt(s.potential / s.count, 4) + " эВ" : "—", ink);
    if (!compact) {
        row(r, yy + 3 * step, "Плотность в боксе", fmt(s.density_g_cm3, 3) + " г/см³", ink);
        yy += step;
    }
    int y0 = yy + 2 * step + 22;
    if (r.bottom() - y0 > 88)
        drawRdf({x, y0, w, r.bottom() - y0});
}
void Window::drawSelection(QRect r) {
    auto &b = now.bodies.at(size_t(selected()));
    int x = r.x(), z = r.right(), y = r.y();
    label(x, y + 21, species(true) + "   /   № " + QString::number(b.id), 17, gold, 650);
    button({z - 92, y + 4, 92, 32}, "Снять", [this] { mark(-1); }, false, "Убрать выделение", "unselect");
    int dy = std::clamp((r.height() - 94) / 5, 21, 30);
    row(r, y + 55, "Соседи", QString::number(b.neighbors), ink);
    row(r, y + 55 + dy,
        light()                  ? "Синглет пары"
        : c.material == AX_ARGON ? "Локальный q₆"
                                 : "Локальный q₃",
        fmt(b.order, 4), accent);
    row(r, y + 55 + 2 * dy, "Скорость", fmt(1.e5 * vec(b.velocity).length(), 1) + " м/с", ink);
    row(r, y + 55 + 3 * dy, "Сила", fmt(vec(b.force).length(), 4) + " эВ/Å", ink);
    if (y + 55 + 4 * dy + 51 < r.bottom()) {
        row(r, y + 55 + 4 * dy, "Масса", fmt(c.mass, 4) + " а.е.м.", ink);
    }
    if ((light() || c.material == AX_WATER) && inspect && !game.active())
        button(
            {x, r.bottom() - 34, r.width(), 34}, light() ? "Открыть H в лаборатории" : "Раскрыть фрагмент",
            [this] {
                stop();
                inspect(now, selected());
            },
            true,
            light() ? "Перейти к отдельному атому или к выбранной паре H₂"
                    : "Раскрыть выбранную молекулу и до четырёх соседних. Ориентации приближённые.",
            "inspect", "inspect");
    else if (y + 55 + 4 * dy + 54 < r.bottom())
        button(
            {x, r.bottom() - 34, r.width(), 34}, "В центр",
            [this] {
                lens.center = vec(now.bodies[selected()].position);
                lens.pan = {};
                lens.zoom = std::max(2.f, lens.zoom);
                refresh();
            },
            false, "Центрировать на выбранном атоме", "center", "aim");
}
void Window::updateRdf() {
    if (curveAt == sim.at().bytes)
        return;
    curveAt = sim.at().bytes;
    // Unordered pair histogram. For large scenes, sample reference sites
    // uniformly in index space, retaining every possible neighbour.
    constexpr int bins = 92;
    double max = std::min(c.box * .499, m.spacing * 3.4), dx = max / bins;
    std::array<double, bins> counts{};
    int stride = std::max(1, int(s.count) / 420);
    int used = 0;
    for (unsigned i = 0; i < s.count; i += stride) {
        ++used;
        auto a = vec(now.bodies[i].position);
        for (unsigned j = 0; j < s.count; j++)
            if (i != j) {
                QVector3D d = vec(now.bodies[j].position) - a;
                if (c.boundary == AX_PERIODIC)
                    for (int k = 0; k < 3; k++)
                        d[k] -= c.box * std::round(d[k] / c.box);
                float rr = d.lengthSquared();
                if (rr >= max * max)
                    continue;
                int idx = std::min(bins - 1, int(std::sqrt(rr) / dx));
                counts[idx]++;
            }
    }
    pairCurve.clear();
    for (int i = 0; i < bins; i++) {
        double v = 4.18879020479 * dx * dx * dx * (1 + 3 * i * (i + 1));
        double y = (s.count > 1) ? counts[i] * std::pow(c.box, 3) / (v * used * (s.count - 1)) : 0;
        pairCurve.emplace_back(float((i + .5) * dx), float(y));
    }
}
void Window::drawRdf(QRect r) {
    updateRdf();
    int x = r.x(), z = r.right(), y = r.y();
    rule(x, y, z, y, border);
    label(x, y + 23, "Радиальная функция", 14, ink, 600, r.width() - 70);
    right(z, y + 23, "g(r)", 14, blue, 650);
    int a = y + 48, b = r.bottom() - 22;
    if (b - a < 16)
        return;
    for (int j = 0; j < 3; j++)
        rule(x, a + j * (b - a) / 2, z, a + j * (b - a) / 2, border);
    float max = 1;
    for (auto pt : pairCurve)
        max = std::max(max, pt.second);
    QPainterPath curve;
    for (int i = 0; i < int(pairCurve.size()); i++) {
        QPointF q(x + (z - x) * i / (pairCurve.size() - 1.), b - (b - a) * pairCurve[i].second / max);
        if (i)
            curve.lineTo(q);
        else
            curve.moveTo(q);
    }
    p->setPen(QPen(blue, 1.7));
    p->setBrush(Qt::NoBrush);
    p->drawPath(curve);
    curve.lineTo(z, b);
    curve.lineTo(x, b);
    curve.closeSubpath();
    QLinearGradient grad(0, a, 0, b);
    grad.setColorAt(0, opacity(blue, 81));
    grad.setColorAt(1, opacity(blue, 6));
    p->fillPath(curve, grad);
    label(x, b + 14, "0", 11, soft);
    right(z, b + 14, fmt(pairCurve.back().first, 1) + " Å", 11, soft);
    if (r.contains(mouse)) {
        int k = std::clamp((mouse.x() - x) * int(pairCurve.size()) / r.width(), 0, int(pairCurve.size()) - 1);
        rule(mouse.x(), a, mouse.x(), b, dim);
        QString hint = fmt(pairCurve[k].first, 2) + " Å   ·   " + fmt(pairCurve[k].second, 2);
        box({x + 3, a - 4, 143, 23}, opacity(bg, 237), 5);
        label(x + 10, a + 7, hint, 12, ink);
    }
    hit(
        r, [] {},
        "Распределение расстояний относительно однородной плотности в боксе. У стенок есть краевой эффект.");
}
} // namespace matter
