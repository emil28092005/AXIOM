#include "window.hpp"
#include "style.hpp"
#include <algorithm>
#include <QRegularExpression>
#include <cmath>
#include <numbers>

namespace matter {
void Window::drawSolid() {
    if (solid.inside) {
        drawBond();
        return;
    }
    auto &b = solid;
    int W = width(), H = height(), L = W - side;
    const int lower = H - std::clamp(H / 4, 187, 264);
    p->fillRect(0, 0, W, top, panel);
    rule(0, top - 1, W, top - 1, border);
    icon(38, 31, "atom", accent, 33);
    label(67, 30, "AXIOM", 21, ink, 750);
    rule(158, 18, 158, 43, border);
    button(
        {178, 13, 139, 36}, ground.visible ? "К кластеру" : "Материя", [this] { closeSolid(); }, false,
        "Назад   [Esc]", "cryo-close", "back");
    if (W >= 1240)
        label(337, 31, "Параводород  /  32 H₂", 16, accent, 620);
    button({W - 696, 13, 147, 36}, "В игру   ↗",
           b.current + 1 == int(b.trace.size()) ? Action([this] { exportQuantum(true); }) : Action{}, false,
           "Сохранить AXQ и запустить игру «Дифракция»   [Ctrl+G]", "play-quantum");
    button({W - 542, 13, 138, 36}, "Образец  ·  AXQ",
           b.current + 1 == int(b.trace.size()) ? Action([this] { exportQuantum(); }) : Action{}, false,
           "Сохранить состояние для продолжения из последней выборки   [Ctrl+S]", "save-quantum");
    button(
        {W - 397, 13, 124, 36}, "Данные  ·  CSV", [this] { exportSolid(); }, false,
        "Все измерения   [Ctrl+D]", "cryo-csv");
    button(
        {W - 266, 13, 124, 36}, "Центры  ·  XYZ", [this] { exportSolid(true); }, false,
        "Центры молекул и происхождение   [Ctrl+E]", "cryo-xyz");
    button(
        {W - 135, 13, 114, 36}, "Снимок", [this] { files(6); }, false, "Сохранить PNG   [S]", "shot",
        "camera");
    b.field = {0, top, L, lower - top};
    solidView(b.field);
    solidPanel({L, top, side, H - top});
    solidPlot({0, lower, L, H - lower});
}
void Window::solidView(QRect a) {
    auto &b = solid;
    auto &sample = b.trace[b.current];
    auto &q = sample.state;
    auto &cam = b.cam;
    auto &data = b.data;
    const int w = a.width(), h = a.height(), top = a.top(), bottom = a.bottom();
    bool paths = b.mode == 1, repeat = b.mode == 3;
    auto mode = [&](int i, int x, int dx, QString label, QString tip) {
        button(
            {x, top + 18, dx, 34}, label,
            [this, i] {
                solid.mode = i;
                solid.dirty = true;
            },
            b.mode == i, tip, "cryo-mode" + QString::number(i));
    };
    if (b.mode == 2) {
        p->fillRect(a, bg);
        const double step = (h - 112) / 13.;
        const double dx = std::sqrt(2.) * step;
        const double cx = w * .5, cy = top + h * .5 + 14;
        for (int i = -4; i <= 4; i++)
            rule(cx + i * dx, cy - 6 * step, cx + i * dx, cy + 6 * step, opacity(border, 110));
        for (int j = -6; j <= 6; j++)
            rule(cx - 4 * dx, cy + j * step, cx + 4 * dx, cy + j * step, opacity(border, 110));
        auto axes = opacity(soft, 112);
        rule(cx - 4 * dx, cy, cx + 4 * dx, cy, axes);
        rule(cx, cy - 6 * step, cx, cy + 6 * step, axes);
        QString tip;
        for (int i = -4; i <= 4; i++)
            for (int j = -6; j <= 6; j++) {
                if (!i && !j)
                    continue;
                double v = sample.diffraction[(i + 4) * 13 + j + 6];
                double rad = step * (.045 + .32 * std::sqrt(v));
                QPointF pt(cx + i * dx, cy - j * step);
                auto cc = std::abs(i) == 2 && std::abs(j) == 2 ? gold : accent;
                QRadialGradient glow(pt, rad * 2.35);
                glow.setColorAt(0, opacity(ink, 249));
                glow.setColorAt(.27, opacity(cc, 215));
                glow.setColorAt(1, opacity(cc, 0));
                p->setBrush(glow);
                p->setPen(Qt::NoPen);
                p->drawEllipse(pt, rad * 2.35, rad * 2.35);
                if (QLineF(pt, mouse).length() <= step * .46)
                    tip = QString("(%1, %1, %2)    I = ").arg(i).arg(j) + fmt(v, 4);
            }
        label(22, bottom - 25, "Сечение (h, h, l)    ·    центр закрыт", 13, dim, 480);
        right(w - 21, bottom - 25, tip.isEmpty() ? "Золотые точки  ·  семейство {111}" : tip, 13, gold, 550,
              342);
    } else {
        QSize resolution = a.size() * std::min(display.gpu.software ? .91 : 1.35, 3060. / std::max(w, h));
        cam.yaw = b.yaw;
        cam.pitch = b.pitch;
        cam.zoom = b.zoom * (repeat ? 1.18 : (w < 780 ? .89 : .96));
        cam.pan = {0, .026};
        cam.color = Order;
        cam.chamber = false;
        cam.selected = b.select;
        data.c.material = AX_HYDROGEN;
        data.c.box = q.box * (repeat ? 3 : 1);
        data.m.spacing = paths ? .43 : 2.16;
        cam.set(a.size(), data);
        if (b.dirty || b.frame.size() != resolution) {
            // A periodic change of origin centres a formed lattice in the
            // cube. Relative positions and all order parameters are unchanged.
            QVector3D offset{};
            const double k = 8 * std::numbers::pi / q.box;
            if (q.bragg > .28)
                for (int axis = 0; axis < 3; ++axis) {
                    double re = 0, im = 0;
                    for (auto centre : q.centroid) {
                        double x = vec(centre)[axis] * k;
                        re += std::cos(x);
                        im += std::sin(x);
                    }
                    offset[axis] = -std::atan2(-im, -re) / k;
                }
            data.bodies.clear();
            auto add = [&](ax_vec src, int i, QVector3D copy = QVector3D{}) {
                ax_body site{};
                auto pt = vec(src) + offset;
                for (int dim = 0; dim < 3; ++dim)
                    pt[dim] -= q.box * std::nearbyint(pt[dim] / q.box);
                site.position = vec(pt + copy);
                site.id = 1 + i;
                site.dense = !repeat || copy.isNull();
                site.ordered = (q.traced && i < 4 && site.dense) || b.select == i + 1;
                data.bodies.push_back(site);
            };
            if (paths)
                for (size_t i = 0; i < sample.points.size(); ++i)
                    add(sample.points[i], int(i % 32));
            else if (repeat) {
                for (int x = -1; x <= 1; x++)
                    for (int y = -1; y <= 1; y++)
                        for (int z = -1; z <= 1; z++)
                            for (int i = 0; i < 32; ++i)
                                add(q.centroid[i], i, QVector3D(x, y, z) * q.box);
            } else
                for (int i = 0; i < 32; ++i)
                    add(q.centroid[i], i);
            data.s.count = uint32_t(data.bodies.size());
            b.frame = display.draw(resolution, cam, data);
            b.dirty = false;
        }
        p->save();
        p->setClipRect(a);
        p->drawImage(a, b.frame);
        auto corner = [&](int index) {
            float d = q.box * .5;
            return cam.project({index & 1 ? d : -d, index & 2 ? d : -d, index & 4 ? d : -d}).toPointF() +
                   a.topLeft();
        };
        for (int k = 0; k < 8; ++k)
            for (int m : {1, 2, 4})
                if (!(k & m)) {
                    QPen pen(opacity(repeat ? accent : soft, repeat ? 184 : 86), 1.1);
                    p->setPen(pen);
                    p->drawLine(corner(k), corner(k | m));
                }
        p->restore();
        const int ruler = qRound(cam.scale * 2), y = bottom - 24;
        rule(22, y, 22 + ruler, y, dim, 1.8);
        rule(22, y - 4, 22, y + 4, dim);
        rule(22 + ruler, y - 4, 22 + ruler, y + 4, dim);
        label(22, y - 17, "2 Å", 12, ink, 550);
        if (b.select > 0) {
            int k = 2 * (b.select - 1);
            QString line =
                QString("H₂ №%1    ·    p⁺ %2 и %3").arg(b.select).arg(q.proton[k]).arg(q.proton[k + 1]);
            if (!q.traced)
                line = QString("Молекула H₂ №%1").arg(b.select);
            if (q.electron[k])
                line += QString("    ·    захвачены e⁻ %1 и %2").arg(q.electron[k]).arg(q.electron[k + 1]);
            right(w - 21, y - 7, line, 14, gold, 590, w - 175);
        } else if (q.traced) {
            dot(w - 226, y - 7, 4.4, gold);
            right(w - 22, y - 7, "Четыре H₂ из первой ячейки", 13, dim, 520, 228);
        }
    }
    label(22, top + 26, "Сборка вещества", 21, ink, 700);
    label(22, top + 53,
          b.mode == 0   ? (q.traced ? "Центры 32 молекул   ·   8 ячеек" : "Центры 32 молекул")
          : b.mode == 1 ? QString("Квантовые пути   ·   %1 точек на H₂").arg(sample.points.size() / 32)
          : repeat      ? "27 копий одной ячейки"
                        : "Дифракция   ·   интенсивность / N²",
          13, dim, 500, w - 440);
    mode(0, w - 398, 90, "Центры", "Среднее по мнимому времени. Щелчок по H₂ покажет исходные частицы.");
    mode(1, w - 302, 74, "Пути", "Квантовое размытие центра каждой молекулы. До 32 срезов для отображения.");
    mode(3, w - 222, 88, "Копии", "Показать 3 × 3 × 3 периодических повтора. В расчёте по-прежнему 32 H₂.");
    mode(2, w - 128, 108, "Дифракция",
         "Модуль суммы амплитуд в квадрате, усреднённый по срезам, без формфактора.");
}
void Window::solidPanel(QRect a) {
    auto &b = solid;
    auto &data = b.trace[b.current];
    auto &q = data.state;
    const bool past = b.current + 1 < int(b.trace.size());
    const bool shortPanel = height() < 795;
    const int L = a.left(), x = L + 21, z = a.right() - 20, w = z - x;
    p->fillRect(a, panel);
    rule(L, a.top(), L, a.bottom(), border);
    QRect rr(x, a.top(), w, a.height());
    bool ordered = q.bragg > .35 && q.q6 > .35;
    int y = top + 31;
    label(x, y, "Состояние", 16, ink, 710);
    right(z, y,
          past        ? "История"
          : b.running ? "Расчёт"
                      : "Пауза",
          13,
          past        ? gold
          : b.running ? accent
                      : dim,
          550);
    y += 43;
    label(x, y, fmt(q.temperature, q.temperature == std::round(q.temperature) ? 0 : 1) + " K", 29, ink, 650);
    right(z, y, ordered ? "Есть ГЦК-порядок" : "Слабый отклик ГЦК", 14, ordered ? gold : dim, 600);
    hit({x, y - 20, w, 40}, {},
        "Условие индикации ГЦК — I{111} и Q₆ выше 0,35. В другой ориентации интенсивность может быть ниже.");
    y += 34;
    int dx = (w + 6) / 4;
    for (int i = 0; i < 4; i++) {
        int t = std::array<int, 4>{60, 35, 27, 21}[i];
        button({x + i * dx, y, dx - 6, 32}, QString::number(t) + " K",
               past ? Action{} : Action([this, t] { coolSolid(t); }), t == q.temperature,
               "Закрепить объём, установить температуру и выполнить ещё 900 проходов",
               "solid-bath" + QString::number(t));
    }
    y += 52;
    rule(x, y, z, y, border);
    y += 26;
    row(rr, y, "Интенсивность {111}", fmt(q.bragg, 3), accent);
    hit({x, y - 12, w, 24}, {},
        "Средняя интенсивность четырёх направлений {111}. Идеальная ГЦК даёт единицу.");
    y += 27;
    row(rr, y, "Порядок Q₆", fmt(q.q6, 3), gold);
    hit({x, y - 12, w, 24}, {}, "Глобальный параметр ориентационного порядка. Для идеальной ГЦК Q₆ ≈ 0,575.");
    y += 27;
    row(rr, y, "Размытие центра", fmt(q.radius_A, 3) + " Å", ink);
    hit({x, y - 12, w, 24}, {}, "Среднеквадратичное расстояние срезов от центра квантового пути");
    y += 27;
    row(rr, y, "Энергия на H₂", fmt(q.kinetic_K + q.potential_K, 2) + " K", ink);
    hit({x, y - 12, w, 24}, {},
        "Мгновенная оценка (K + U) / kᵦ относительно раздельных H₂. Для среднего нужны многие выборки.");
    y += 27;
    row(rr, y, "Давление внутри", fmt(q.pressure_MPa, 1) + " МПа", ink);
    hit({x, y - 12, w, 24}, {},
        "Мгновенная вириальная оценка. Может сильно отличаться от внешнего давления.");
    y += 25;
    rule(x, y, z, y, border);
    y += 26;
    label(x, y, "Плотность", 13, dim, 480);
    right(z, y, fmt(data.density(), 5).replace(QRegularExpression("0$"), "") + " Å⁻³", 14, ink, 580);
    y += 27;
    row(rr, y, "Период", fmt(q.box, 3) + " Å", ink);
    y += 27;
    row(rr, y, "Срезы пути", QString::number(q.beads), ink);
    y += 23;
    button({x, y, int(.48 * w), 34}, "Уточнить  ×2",
           past || q.beads >= 256 ? Action{} : Action([this] { coolSolid(solid.temperature, true); }), false,
           "Добавить между срезами новые точки и выполнить 400 проходов   [U]", "refine-solid");
    button(
        {x + int(.48 * w) + 7, y, w - int(.48 * w) - 7, 34},
        b.loaded.isEmpty() ? "Другое зерно" : "Новый опыт",
        [this] {
            journey = 0;
            if (!solid.loaded.isEmpty())
                startSolid();
            else
                restartSolid(solid.seed + 1);
        },
        false, "Новые случайные положения тех же 32 молекул. Порядок может не возникнуть.", "other-solid");
    y += 57;
    rule(x, y, z, y, border);
    y += 24;
    label(x, y, "Монте-Карло", 15, ink, 650);
    right(z, y, "Зерно " + QString::number(b.seed), b.seed >= 10000000000ULL ? 11 : 13, dim, 500, 160);
    y += 22;
    if (!past && b.growth.stage != Growth::Off) {
        const auto &g = b.growth;
        auto title = QString("Цикл %1 из %2").arg(g.cycle).arg(g.limit);
        QString state = g.stage == Growth::Confirmed ? "Порядок устойчив"
                        : g.stage == Growth::Limit   ? "Лимит циклов"
                        : g.stage == Growth::Holding ? "Проверка"
                                                     : "Охлаждение";
        row(rr, y + 8, title, state, g.stage == Growth::Limit ? gold : accent);
        QString detail = g.stage == Growth::Confirmed
                             ? "Обе проверки пройдены. Нажмите P для охлаждения при одной атмосфере."
                         : g.stage == Growth::Limit
                             ? "Устойчивого сигнала нет. A запускает новую серию с тех же координат."
                         : g.stage == Growth::Holding
                             ? "Первый сигнал есть. Ещё 500 проходов при 21 K для подтверждения."
                             : "Нагрев и охлаждение одной смеси до двух сильных сигналов при 21 K.";
        body({x, y + 30, w, height() - y - 35}, detail, 13, dim);
        if (height() - y > 162)
            body({x, y + 102, w, height() - y - 110},
                 "В каждом измерении нужны средние I {111} и Q₆ выше 0,35 за 100 проходов.", 13, soft);
        return;
    }
    if (data.target >= 0) {
        row(rr, y + 8, "Внешнее давление", data.target == .101325 ? "1 атм" : fmt(data.target, 1) + " МПа",
            accent);
        row(rr, y + 34, "Молярный объём", fmt(data.molar(), 3) + " см³/моль", ink);
        auto material = medium();
        if (material.speed > 0) {
            button(
                {x, y + 54, w, 34}, "Эхо    ·    " + fmt(material.speed, 0) + " м/с    ↗",
                [this] { exportMedium(); }, true,
                "Сохранить параметры этой серии и запустить «Эхо»   [Ctrl+M]", "export-medium");
            if (height() - y > 144)
                body({x, y + 96, w, height() - y - 101},
                     "Модуль " + fmt(material.bulk, 1) +
                         " МПа за последние 1 000 проходов. Оценка по одной серии без учёта сдвига.",
                     13, dim);
        } else if (material.available > 0 && height() - y > 100)
            body({x, y + 54, w, height() - y - 57},
                 material.limited > 0
                     ? "Сработало ограничение плотности. Модуль не оценён."
                     : "До оценки модуля для «Эха» ещё " + QString::number((140 - material.available) * 10) +
                           " проходов при тех же условиях.",
                 13, dim);
        else if (height() - y > 100)
            body({x, y + 54, w, height() - y - 57},
                 data.volume.limited > 0 ? "Сработало ограничение плотности. Измерения могут быть смещены."
                                         : "Объём усредняется за 10 проходов. Давление внутри показано для "
                                           "последней конфигурации.",
                 13, data.volume.limited > 0 ? gold : dim);
        return;
    }
    QString info =
        past ? "Вы смотрите прошлую выборку. Нажмите End, чтобы вернуться к последней."
        : !b.loaded.isEmpty()
            ? "Открыт образец AXQ. «Продолжить» использует сохранённые квантовые пути и состояние генератора."
            : "Номера частиц сохраняются. Молекулы подготовлены в пара-состоянии при заданной плотности. "
              "Проходы не соответствуют физическому времени.";
    body({x, y, w, height() - y - 8}, info, shortPanel ? 12 : 13, dim);
    if (!past && b.loaded.isEmpty() && height() - y > 144) {
        body({x, y + 95, w, height() - y - 98},
             "Показан один из возможных исходов. Для измерений проверьте сходимость по числу срезов.", 13,
             soft);
    }
}
void Window::solidPlot(QRect a) {
    auto &b = solid;
    auto &frame = b.trace[b.current];
    int w = a.width(), y = a.top(), h = height();
    p->fillRect(a, panel);
    rule(0, y, w, y, border);
    button(
        {20, y + 7, 129, 30}, b.volumePlot ? "Объём   ▾" : "Порядок   ▾",
        [this, y] {
            pop(
                {20, y + 39}, {"Порядок", "Молярный объём"},
                [this](int i) {
                    solid.volumePlot = i == 1;
                    update();
                },
                solid.volumePlot ? 1 : 0);
        },
        false, "Сменить вид графика", "solid-chart");
    button(
        {156, y + 7, 146, 30}, "Давление   ▾",
        b.current + 1 == int(b.trace.size()) ? Action([this, y] { pressureMenu({156, y + 39}); }) : Action{},
        b.pressure >= 0, "Изменить внешнее давление или охладить до 4,2 K при 1 атм   [P]", "pressure-menu");
    if (!b.volumePlot) {
        bool enabled = b.current + 1 == int(b.trace.size());
        QString title =
            b.growth.active() ? QString("Цикл %1 / %2").arg(b.growth.cycle).arg(b.growth.limit) : "Автоциклы";
        button({309, y + 7, 122, 30}, title,
               enabled ? Action([this] {
                   if (solid.growth.active())
                       switchSolid();
                   else
                       grow();
               })
                       : Action{},
               b.growth.active(),
               "До 12 циклов из текущего состояния. Повторный щелчок ставит на паузу   [A]", "auto-grow");
    }
    int l = 59, r = w - 23, u = y + 50, v = h - 84;
    b.plot = {l, u, r - l, v - u};
    auto &data = b.trace;
    if (b.volumePlot)
        drawVolume(b.plot);
    else {
        dot(w - 266, y + 23, 4, accent);
        label(w - 253, y + 23, "I {111}", 13, dim);
        dot(w - 154, y + 23, 4, gold);
        label(w - 141, y + 23, "Порядок Q₆", 13, dim);
        auto px = [&](int t) { return l + (r - l) * t / b.goal; };
        auto py = [&](double value) { return v - qRound((v - u) * std::min(1., value / .8)); };
        for (double value : {.0, .4, .8}) {
            int pos = py(value);
            rule(l, pos, r, pos, border);
            right(44, pos, fmt(value, 1), 12, dim, 520, 38);
        }
        int start = 0;
        for (int i = 1; i <= int(data.size()); ++i) {
            if (i < int(data.size()) && data[i].state.temperature == data[i - 1].state.temperature)
                continue;
            int a = px(data[std::max(0, start - 1)].at), z = px(data[i - 1].at);
            double t = data[start].state.temperature;
            auto col = t >= 35 ? gold : accent;
            p->fillRect(a, u, z - a, v - u, opacity(col, 12));
            if (z - a >= 46)
                text({a, v + 1, z - a, 24}, fmt(t, t == std::round(t) ? 0 : 1) + " K", 12, col, 500,
                     Qt::AlignCenter);
            if (i < int(data.size()))
                rule(z, u, z, v, soft);
            start = i;
        }
        for (bool bragg : {true, false}) {
            QPainterPath line;
            for (int i = 0; i < int(data.size()); ++i) {
                QPointF pt(px(data[i].at), py(bragg ? data[i].state.bragg : data[i].state.q6));
                if (!i)
                    line.moveTo(pt);
                else
                    line.lineTo(pt);
            }
            p->setPen(QPen(bragg ? accent : gold, 1.95));
            p->setBrush(Qt::NoBrush);
            p->drawPath(line);
        }
        int at = px(frame.at);
        rule(at, u, at, v, opacity(ink, 178), 1.3);
        dot(at, py(frame.state.bragg), 3.7, accent);
        dot(at, py(frame.state.q6), 3.7, gold);
    }
    hit(
        b.plot,
        [this] {
            int pos = qRound((mouse.x() - solid.plot.left()) / double(solid.plot.width()) * solid.goal / 10.);
            browseSolid(pos);
        },
        "Перейти к выбранной конфигурации   [← / →]", "cryo-plot");
    int cy = h - 53;
    bool past = b.current + 1 < int(data.size());
    button(
        {20, cy, 147, 35},
        b.running           ? "Пауза"
        : past              ? "К расчёту"
        : b.total >= b.goal ? "+250 шагов"
                            : "Продолжить",
        [this] { switchSolid(); }, false, "Пауза или продолжение из последней конфигурации   [Пробел]",
        "cryo-pause", b.running ? "pause" : "play", true);
    button(
        {174, cy, 125, 35}, "Сначала",
        [this] {
            journey = 0;
            restartSolid(solid.seed);
        },
        false,
        b.loaded.isEmpty() ? "Повторить охлаждение с тем же зерном   [Home]"
                           : "Вернуть загруженную выборку   [Home]",
        "cryo-reset", "reset");
    if (w > 820)
        button({306, cy, 141, 35}, "Нагреть до 60 K", past ? Action{} : Action([this] { coolSolid(60); }),
               false, "Снова прогреть образец", "cryo-reheat");
    button(
        {w > 820 ? 454 : 306, cy, 140, 35}, "Внутри H₂   →", [this] { enterBond(); }, b.select > 0,
        "От выбранной молекулы к электронной плотности и колебаниям   [Enter]", "cryo-bond");
    right(w - 23, cy + 18, QString("Проход  %1 / %2").arg(frame.at).arg(b.goal), 14, ink, 580,
          w > 820 ? 201 : 181);
}
} // namespace matter
