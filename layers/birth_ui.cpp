#include "viewer.hpp"
#include "matter/style.hpp"
#include <QPainterPath>
#include <QDateTime>
#include <QDir>
#include <QUuid>

namespace layers {
using namespace matter;
void Viewer::launchTrace(int id) {
    if (!timeline || active() || atOrigin)
        return;
    if (id)
        require(id >= 1 && id <= 96, "Номер молекулы должен быть от 1 до 96");
    running = follow = awaiting = false;
    pattern.reset();
    rings.clear();
    status.clear();
    local = false;
    planeIndex = -1;
    driving = false;
    atOrigin = true;
    beforeTrace = camera;
    camera = {};
    camera.zoom = 1.08;
    camera.pitch = 11;
    camera.yaw = -21;
    try {
        traceSelect(id ? id : std::max(selection, 1));
    } catch (...) {
        traceLeave();
        throw;
    }
}
void Viewer::traceLeave() {
    if (!atOrigin)
        return;
    atOrigin = running = pendingAtoms = false;
    camera = beforeTrace;
    changed();
}
void Viewer::traceReturn(int next) {
    traceLeave();
    if (next == Feed && timeline->page[Feed].size())
        choose(Feed, 0);
    if (next == P4 && !timeline->page[P4].empty()) {
        choose(P4);
        togglePath();
    }
}
void Viewer::traceSelect(int id) {
    int cell = (id - 1) / 4;
    require(id >= 1 && id <= 96, "Номер молекулы должен быть от 1 до 96");
    if (!history || whichCell != cell || tracing != current || traceFailed) {
        auto h = std::make_shared<OriginTrace>(current, timeline->source, cell, false);
        history = std::move(h);
        tracing = current;
        whichCell = cell;
        traceFailed = false;
        running = pendingAtoms = nuclei = false;
        clockAt = eventBeat = 0;
        seen = 8;
    }
    if (!ready() && !reconstruct.valid() && !traceFailed)
        loadTrace();
    selection = id;
    changed();
}
void Viewer::loadTrace() {
    reconstruct =
        std::async(std::launch::async, [dir = tracing, ids = timeline->source, index = whichCell] {
            return std::make_shared<OriginTrace>(dir, ids, index);
        });
}
void Viewer::pumpTrace(bool block) {
    if (!reconstruct.valid())
        return;
    if (!block && reconstruct.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready)
        return;
    try {
        auto result = reconstruct.get();
        if (result->cell == whichCell && result->atomSeed == history->atomSeed &&
            result->gasSeed == history->gasSeed) {
            history = std::move(result);
            if (atOrigin && pendingAtoms) {
                auto play = running;
                traceSwitch(true);
                running = play;
            }
        } else if (atOrigin)
            loadTrace();
        changed();
    } catch (...) {
        traceFailed = true;
        running = pendingAtoms = false;
        if (atOrigin)
            throw;
    }
}
void Viewer::traceSwitch(bool atoms, int index) {
    if (atoms && !ready()) {
        pendingAtoms = !traceFailed;
        notify(traceFailed ? "Расчёт камеры не прошёл проверку" : "Сверяем траекторию с исходной камерой…");
        return;
    }
    nuclei = atoms;
    pendingAtoms = running = false;
    status.clear();
    eventBeat = 0;
    if (atoms)
        clockAt = std::clamp(index, 0, atomEnd());
    else
        seen = std::clamp(index, 0, 8);
    changed();
}
void Viewer::tracePlay() {
    if (running) {
        running = false;
        pendingAtoms = false;
    } else {
        if (!nuclei && seen == 8)
            seen = 0;
        if (nuclei && clockAt >= atomEnd())
            clockAt = 0;
        running = true;
        eventBeat = 0;
    }
    changed();
}
void Viewer::traceTick() {
    if (!running || pendingAtoms)
        return;
    if (!nuclei) {
        if (++eventBeat < (display.gpu.software ? 10 : 21))
            return;
        eventBeat = 0;
        if (seen < 8)
            ++seen;
        else {
            traceSwitch(true);
            running = !traceFailed;
        }
    } else {
        clockAt = std::min(atomEnd(), clockAt + traceStride);
        if (clockAt == atomEnd())
            running = false;
    }
    changed();
}
void Viewer::traceSeek(int x) {
    const double t = std::clamp((x - chart.left()) / double(chart.width()), 0., 1.);
    if (!nuclei) {
        traceSwitch(false, qRound(t * 8));
        return;
    }
    auto &frames = history->frames;
    auto it = std::lower_bound(frames.begin(), frames.end(), t * frames.back().state.time,
                               [](auto &a, double fs) { return a.state.time < fs; });
    traceSwitch(true, int(it - frames.begin()));
}
void Viewer::tracePick(QPoint p) {
    if (!nuclei)
        return;
    int id = lens.pick(snapshot, p - scene.topLeft());
    if (id <= 0)
        return;
    for (int k = 0; k < 8; k++)
        if (int(history->protons[k]) == id / 4) {
            traceSelect(whichCell * 4 + k / 2 + 1);
            return;
        }
}
void Viewer::traceExport() {
    if (!ready()) {
        notify("Дождитесь проверки камеры");
        return;
    }
    running = false;
    auto base = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    auto dest = (base.isEmpty() ? QDir::homePath() : base) + "/AXIOM/Камера_" +
                QString::number(1 + whichCell) + "_" +
                QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + "_" +
                QUuid::createUuid().toString(QUuid::Id128).left(4);
    history->exportCell(dest.toStdString());
    notify("CSV и XYZ   ·   " + dest);
}
void Viewer::traceKey(int k) {
    if (k == Qt::Key_H || k == Qt::Key_0 || k == Qt::Key_Escape) {
        traceReturn();
        return;
    }
    if (k == Qt::Key_Return || k == Qt::Key_Enter) {
        traceReturn(Feed);
        return;
    }
    if (k == Qt::Key_Q && !timeline->page[P4].empty()) {
        traceReturn(P4);
        return;
    }
    if (k == Qt::Key_S) {
        traceExport();
        return;
    }
    if (k == Qt::Key_M) {
        driveEnter();
        return;
    }
    if (k >= Qt::Key_1 && k <= Qt::Key_8) {
        choose(k - Qt::Key_1);
        return;
    }
    if (k == Qt::Key_PageDown || k == Qt::Key_PageUp) {
        traceSelect(1 + (selection - 1 + count + (k == Qt::Key_PageDown ? 1 : -1)) % count);
        return;
    }
    if (k == Qt::Key_Space) {
        tracePlay();
        return;
    }
    if (k == Qt::Key_B && ready()) {
        traceSwitch(true, history->persistent(history->focus(selection)));
        return;
    }
    if (k == Qt::Key_T || k == Qt::Key_Tab) {
        traceSwitch(!nuclei, nuclei ? 8 : clockAt);
        return;
    }
    if (k == Qt::Key_F) {
        camera = {};
        camera.zoom = 1.08;
        camera.pitch = 11;
        camera.yaw = -21;
        changed();
        return;
    }
    if (k == Qt::Key_Left || k == Qt::Key_Right)
        traceSwitch(nuclei, (nuclei ? clockAt : seen) + (k == Qt::Key_Right ? 1 : -1));
    if (k == Qt::Key_Home || k == Qt::Key_End)
        traceSwitch(nuclei, k == Qt::Key_Home ? 0 : nuclei ? atomEnd() : 8);
    if (k == Qt::Key_Up || k == Qt::Key_Down) {
        traceStride = std::clamp(k == Qt::Key_Up ? traceStride * 2 : traceStride / 2, 1, 16);
        update();
    }
}

void Viewer::traceHeader() {
    int x = 273;
    button(
        {x, 12, 108, 35}, "Фотоны", [this] { traceSwitch(false, 8); }, "Излучение при захвате электронов",
        !nuclei);
    button(
        {x + 115, 12, 112, 35}, "Связи H₂", [this] { traceSwitch(true, clockAt); },
        "Динамика восьми атомов", nuclei);
    x += 247;
    button(
        {x, 12, 36, 35}, "‹", [this] { traceKey(Qt::Key_PageUp); }, "Предыдущая молекула   [Page Up]",
        false, 21);
    text(x + 98, 29, "H₂   № " + QString::number(selection), 16, ink, 710, 112, 1);
    button(
        {x + 162, 12, 36, 35}, "›", [this] { traceKey(Qt::Key_PageDown); },
        "Следующая молекула   [Page Down]", false, 21);
    if (width() >= 1210)
        text(x + 226, 29, QString("Камера %1 / 24").arg(whichCell + 1), 14, dim, 600, width() - 1060);
    int end = width() - 18;
    button({end - 308, 12, 118, 35}, "CSV и XYZ", ready() ? Handler([this] { traceExport(); }) : Handler{},
           "Сохранить данные камеры в папку AXIOM   [S]", false, 14);
    button(
        {end - 182, 12, 182, 35}, "К образцу   ·   Esc", [this] { traceReturn(); },
        "Вернуться с этой молекулой", true);
}
void Viewer::traceDraw() {
    if (nuclei)
        traceAtoms();
    else
        traceCapture();
    traceInspector();
    traceChart();
}
void Viewer::traceCapture() {
    int y = scene.y();
    int pair = history->focus(selection);
    auto colorOf = [&](unsigned p) {
        return p == history->protons[2 * pair] ? accent : p == history->protons[2 * pair + 1] ? gold : blue;
    };
    text(24, y + 31, "Рекомбинация водорода", 20, ink, 700);
    text(24, y + 58, "Газ   ·   10 000 K   ·   10¹¹ см⁻³", 14, dim);
    text(split - 24, y + 31, "p⁺  +  e⁻   →   H(1s)  +  γ", 20, accent, 680, 320, 2);
    text(split - 24, y + 58,
         "Камера " + QString::number(whichCell + 1) + "   ·   8 протонов и 8 электронов", 14, dim, 500, 370,
         2);
    // Each line is a discrete recombination photon, with equal height.
    // The colours identify the participants, not the actual UV wavelengths.
    int first = y + 95, last = bottom - 186;
    text(24, first, "Ультрафиолет   ·   длина волны, нм", 15, ink, 600);
    text(split - 24, first, seen ? fmt(history->photons[seen - 1].nm, 3) + " нм" : "До первого захвата", 15,
         seen ? colorOf(history->photons[seen - 1].p) : dim, 660, 210, 2);
    first += 19;
    QRect field(25, first, split - 50, last - first);
    rectFill(field, QColor("#060f19"), border);
    int lo = 70;
    for (auto &c : history->photons)
        while (c.nm < lo + 1 && lo >= 5)
            lo -= 5;
    int hi = 95;
    auto px = [&](double value) { return 41. + (split - 82.) * (value - lo) / (hi - lo); };
    for (int value = lo; value <= hi; value += 5) {
        double x = px(value);
        line({x, first + 1.}, {x, last + 4.}, border);
        text(int(x), last + 19, QString::number(value), 13, dim, 550, 48, 1);
    }
    for (int j = 0; j < seen; j++) {
        const auto &c = history->photons[j];
        const double x = px(c.nm);
        auto color = colorOf(c.p);
        for (int pass = 4; pass >= 1; pass--)
            line({x, first + 9.}, {x, last - 9.},
                 opacity(color, pass == 1   ? 255
                                : pass == 2 ? 44
                                            : 15),
                 pass == 1 ? 2.1 : double(pass * pass));
        if (j == seen - 1) {
            auto a = QPointF(x, first + 8.);
            g->setBrush(ink);
            g->setPen(Qt::NoPen);
            g->drawPolygon(QPolygonF{a, a + QPointF(-5, -7), a + QPointF(5, -7)});
        }
        actions.push_back({{int(x) - 3, first, 7, last - first},
                           [this, j] { traceSwitch(false, j + 1); },
                           QString("Фотон %1   ·   %2 нм   ·   %3 эВ")
                               .arg(j + 1)
                               .arg(fmt(c.nm, 4))
                               .arg(fmt(c.energy, 4))});
    }
    y = last + 61;
    text(24, y, QString("Атомы H    %1 / 8").arg(seen), 16, ink, 690);
    text(split - 24, y, "Цветом выделены ядра будущей H₂ № " + QString::number(selection), 14, dim, 500,
         418, 2);
    int step = (split - 40) / 8;
    for (unsigned p = 1; p <= 8; p++) {
        unsigned e = 0;
        for (int j = 0; j < seen; j++)
            if (history->photons[j].p == p)
                e = history->photons[j].e;
        int x = 20 + (int(p) - 1) * step;
        auto col = colorOf(p);
        rectFill({x + 4, y + 21, step - 8, 78}, opacity(col, e ? 24 : 8), opacity(col, e ? 148 : 59), 8);
        text(x + step / 2, y + 44, "p⁺ " + QString::number(history->offset() + p), 16, col, 680, step - 10,
             1);
        text(x + step / 2, y + 75, e ? "e⁻ " + QString::number(history->offset() + e) : "ион", 15,
             e ? ink : soft, 530, step - 12, 1);
        int k =
            int(std::find(history->protons.begin(), history->protons.end(), p) - history->protons.begin());
        actions.push_back({{x + 4, y + 21, step - 8, 78},
                           [this, k] { traceSelect(whichCell * 4 + k / 2 + 1); },
                           "Показать два ядра этой молекулы"});
    }
}
void Viewer::traceAtoms() {
    auto &a = history->frames[clockAt];
    int pair = history->focus(selection);
    unsigned p = history->protons[2 * pair], q = history->protons[2 * pair + 1];
    auto code = [&](unsigned id) { return id * 4 + (id == p ? 0 : id == q ? 1 : 2); };
    snapshot = {};
    snapshot.c = history->config;
    snapshot.s = a.state;
    OriginTrace::ensure(ax_properties_of(AX_HYDROGEN, &snapshot.m));
    for (auto b : a.bodies) {
        b.id = code(b.id);
        snapshot.bodies.push_back(b);
    }
    for (int k = 0; k < a.count; k++) {
        auto item = a.formed[k];
        item.first = code(item.first);
        item.second = code(item.second);
        snapshot.pairs.push_back(item);
    }
    lens = camera;
    lens.color = Molecule;
    lens.chamber = true;
    lens.selected = -1;
    renderScene();
    int y = scene.y();
    const auto &link = a.finalPairs[pair];
    text(22, y + 30, QString("Камера %1   ·   8 атомов H").arg(whichCell + 1), 19, ink, 700);
    text(22, y + 57,
         clockAt ? (a.bath ? "Термостат   ·   300 К" : "Без теплообмена") : "Перенос нейтрального газа", 14,
         dim);
    text(split - 22, y + 31, QString("Образовалось   %1 H₂").arg(a.count), 18, accent, 680, 294, 2);
    text(split - 22, y + 58, fmt(a.state.time, 2) + " фс", 15, ink, 600, 215, 2);
    const double r = lens.projectedRadius(snapshot);
    std::array<QPointF, 8> projected{};
    for (auto &b : a.bodies)
        projected[b.id - 1] = lens.project(vec(b.position)).toPointF() + scene.topLeft();
    QRect first;
    for (unsigned id : {p, q}) {
        auto pos = projected[id - 1];
        const double side = id == p ? -1. : 1.;
        QColor c = id == p ? accent : gold;
        auto label = "p⁺ " + QString::number(history->offset() + id);
        QRect best;
        double minimum = 1.e10;
        // Keep the labels away from both nuclei and the temperature readout.
        for (int step = 0; step < 16; step++) {
            double theta = step * pi / 8.;
            auto shift = QPointF(std::cos(theta) * (r + 53.), std::sin(theta) * (r + 34.)) * side;
            int x = std::clamp(qRound(pos.x() + shift.x()), 40, split - 40);
            int yy = std::clamp(qRound(pos.y() + shift.y()), y + 84, bottom - 45);
            QRect rect(x - 33, yy - 13, 66, 26);
            double cost = first.isValid() && first.adjusted(-6, -5, 6, 5).intersects(rect) ? 10000 : 0;
            for (auto &neighbor : projected) {
                double dx = std::max(0., std::abs(neighbor.x() - x) - 33.);
                double dy = std::max(0., std::abs(neighbor.y() - yy) - 13.);
                cost += std::max(0., r + 4. - std::hypot(dx, dy));
            }
            cost += 1. - std::cos(theta - pi / 4);
            if (cost < minimum) {
                minimum = cost;
                best = rect;
            }
        }
        first = best;
        auto u = QPointF(best.center());
        auto vec = u - pos;
        line(pos + vec * (r / std::max(r, QLineF(u, pos).length())), u, c, 1.3);
        rectFill(best, opacity(bg, 220), opacity(c, 179), 6);
        text(int(u.x()) + 1, int(u.y()) + 1, label, 13, c, 650, 64, 1);
    }
    scaleBar(1.);
    text(split - 22, bottom - 25, link.bound ? "Выбранная пара связана" : "Выбранные ядра разделены", 14,
         link.bound ? accent : dim, 640, 327, 2);
    g->restore();
}
void Viewer::traceInspector() {
    const int top = scene.y(), x = split + 22, w = width() - split - 44;
    g->fillRect(split, top, width() - split, height() - top, panel);
    line({double(split), double(top)}, {double(split), double(height())}, border);
    int dy = std::clamp((height() - 330) / 13, 31, 42);
    int y = top + 31;
    const auto &t = *history;
    const auto pair = t.focus(selection);
    auto row = [&](QString label, QString value, QColor c = ink) {
        text(x, y, label, 14, dim, 500, int(w * .56));
        text(x + w, y, value, 15, c, 650, int(w * .44), 2);
        y += dy;
    };
    if (!nuclei) {
        text(x, y, "Захват электронов", 19, ink, 710);
        y += 39;
        text(x, y, "Время, с", 13, dim, 600);
        text(x + w * .38, y, "p⁺", 14, dim, 600, 48, 1);
        text(x + w * .59, y, "e⁻", 14, dim, 600, 48, 1);
        text(x + w, y, "Фотон, эВ", 13, dim, 600, 90, 2);
        y += dy;
        double energy = 0.;
        for (int i = 0; i < 8; i++) {
            auto &c = t.photons[i];
            QRect r(x - 8, y - dy / 2 + 1, w + 16, dy - 2);
            bool arrived = i < seen;
            if (arrived)
                energy += c.energy;
            QColor col = !arrived                         ? soft
                         : c.p == t.protons[2 * pair]     ? accent
                         : c.p == t.protons[2 * pair + 1] ? gold
                                                          : ink;
            if (seen == i + 1 || r.contains(hover))
                rectFill(r, opacity(col, 18), opacity(col, 65), 6);
            text(x, y, arrived ? fmt(c.time, 2) : "—", 14, arrived ? dim : soft, 500, w * .3);
            text(x + w * .38, y, arrived ? QString::number(t.offset() + c.p) : "·", 15, col, 650, 55, 1);
            text(x + w * .59, y, arrived ? QString::number(t.offset() + c.e) : "·", 15, col, 650, 55, 1);
            text(x + w, y, arrived ? fmt(c.energy, 4) : "·", 14, col, 620, 92, 2);
            actions.push_back({r, [this, i] { traceSwitch(false, i + 1); },
                               "Перейти к событию " + QString::number(i + 1)});
            y += dy;
        }
        line({double(x), y - 6.}, {double(x + w), y - 6.}, border);
        y += dy / 2 + 4;
        row("Излучено", fmt(energy, 3) + " эВ", accent);
        row("Свободные e⁻", QString::number(8 - seen));
        int bottomY = height() - 69;
        QColor color = ready() ? accent : traceFailed ? rose : gold;
        dot({x + 4., bottomY - 29.}, 4, color);
        text(x + 17, bottomY - 29,
             ready()       ? "Расчёт совпал с файлом AXM"
             : traceFailed ? "Ошибка проверки"
                           : "Проверяем траекторию…",
             13, color, 620, w - 15);
        button(
            {x, bottomY, w, 43}, "К движению ядер   →", [this] { traceSwitch(true); },
            "Положения и скорости заданы в новой камере", false, 15, true);
    } else {
        const auto &a = t.frames[clockAt];
        const auto &bond = a.finalPairs[pair];
        text(x, y, "Молекула № " + QString::number(selection), 19, ink, 720, w);
        y += 44;
        for (int j = 0; j < 4; j++) {
            int i = t.cell * 4 + j + 1;
            int u = (w + 6) / 4;
            button(
                {x + u * j, y - 17, u - 6, 35}, QString::number(i), [this, i] { traceSelect(i); },
                "Четыре итоговые молекулы камеры", j == pair, 15);
        }
        y += 50;
        for (int j = 0; j < 2; j++) {
            auto pi = t.offset() + t.protons[2 * pair + j];
            auto ei = t.offset() + t.electrons[2 * pair + j];
            QColor c = j ? gold : accent;
            dot({x + 6., double(y)}, 5, c);
            text(x + 24, y, "Ядро " + QString::number(pi), 15, c, 680, w / 2 - 24);
            text(x + w, y, "Электрон " + QString::number(ei), 14, ink, 530, w / 2, 2);
            y += dy;
        }
        line({double(x), y - 5.}, {double(x + w), y - 5.}, border);
        y += dy / 2 + 8;
        row("Расстояние", fmt(bond.distance, 4) + " Å", bond.bound ? accent : gold);
        row("Вес синглета", bond.singlet >= 0 ? fmt(bond.singlet, 4) : "—");
        row("Температура", fmt(a.state.temperature, 1) + " K");
        row("Кинетическая", fmt(a.state.kinetic, 4) + " эВ");
        row("Потенциальная", fmt(a.state.potential, 4) + " эВ");
        row("Тепло в камеру", fmt(a.state.heat, 4) + " эВ");
        int begin = t.persistent(pair);
        button(
            {x, y - 8, w, 37}, "Связь с " + fmt(t.frames[begin].state.time, 1) + " фс   ↗",
            [this, begin] { traceSwitch(true, begin); }, "Первый отсчёт последней непрерывной серии   [B]",
            true, 14);
        if (y + 65 < height() - 93)
            text(x, y + 57, "Проверено 210 фс без термостата", 13, dim, 530, w);
        int z = height() - 69;
        button({x, z, (w - 8) / 2, 42}, "Сжатие  ↗",
               timeline->page[Feed].empty() ? Handler{} : Handler([this] { traceReturn(Feed); }),
               "Отметить эту молекулу в начале сжатия   [Enter]", false, 14, true);
        button({x + w / 2 + 4, z, (w - 8) / 2, 42}, "Путь H₂  ↗",
               timeline->page[P4].empty() ? Handler{} : Handler([this] { traceReturn(P4); }),
               "Перейти к 256 квантовым срезам этой же молекулы   [Q]", true, 14);
    }
}
void Viewer::traceChart() {
    int y = bottom + 28;
    g->fillRect(0, bottom, split, height() - bottom, panel);
    line({0., double(bottom)}, {double(split), double(bottom)}, border);
    button(
        {20, y - 16, 110, 33},
        running                                                      ? "Пауза"
        : (!nuclei && seen == 8) || (nuclei && clockAt >= atomEnd()) ? "Повтор"
                                                                     : "Пуск",
        [this] { tracePlay(); }, "Запуск и пауза   [Пробел]", running);
    const auto &t = *history;
    text(147, y,
         nuclei ? fmt(t.frames[clockAt].state.time, 1) + " фс" : QString("Захват   %1 / 8").arg(seen), 15,
         ink, 650, 160);
    text(303, y, nuclei ? "Межъядерное расстояние, Å" : "Суммарная энергия фотонов, эВ", 14, dim, 600,
         split - 466);
    if (nuclei) {
        button(
            {split - 151, y - 15, 129, 30}, QString("Шагов    ×%1").arg(traceStride),
            [this] {
                traceStride = traceStride == 16 ? 1 : traceStride * 2;
                update();
            },
            "Отсчёты за кадр   [↑ ↓]", false, 13);
    } else
        text(split - 21, y, "По событиям", 13, dim, 560, 135, 2);
    chart = {61, bottom + 56, split - 94, height() - bottom - 86};
    int j = history->focus(selection);
    double max = 2.;
    if (nuclei) {
        for (auto &f : t.frames)
            max = std::max(max, std::ceil(f.finalPairs[j].distance));
    } else
        max = std::ceil(t.emitted / 20.) * 20.;
    auto px = [&](int i) {
        return chart.x() +
               chart.width() * (nuclei ? t.frames[i].state.time / t.frames.back().state.time : i / 8.);
    };
    auto py = [&](double v) { return chart.y() + chart.height() * (1. - v / max); };
    for (double v : {0., .5 * max, max}) {
        text(32, int(py(v)), fmt(v, int(v != std::floor(v))), 12, dim, 510, 48, 1);
        line({double(chart.x()), py(v)}, {double(chart.right()), py(v)}, border);
    }
    int index = nuclei ? clockAt : seen, n = nuclei ? atomEnd() : 8;
    if (nuclei) {
        double start = px(int(history->isolated));
        g->fillRect(QRectF(start, py(max), px(n) - start, chart.height()), opacity(blue, 21));
    }
    double v = 0., picked = 0.;
    QPainterPath path;
    for (int i = 0; i <= n; i++) {
        if (nuclei)
            v = t.frames[i].finalPairs[j].distance;
        else if (i)
            v += t.photons[i - 1].energy;
        if (i == index)
            picked = v;
        if (i == 0)
            path.moveTo(px(i), py(v));
        else
            path.lineTo(px(i), py(v));
        if (!nuclei)
            dot({px(i), py(v)}, 3, i <= index ? accent : soft);
    }
    g->setBrush(Qt::NoBrush);
    g->setPen(QPen(soft, 1.3));
    g->drawPath(path);
    g->save();
    g->setClipRect(QRectF(0, bottom, px(index), height() - bottom));
    g->setPen(QPen(nuclei ? gold : accent, 1.65));
    g->drawPath(path);
    g->restore();
    line({px(index), py(max) - 4}, {px(index), py(0.) + 4}, ink, 1.3);
    dot({px(index), py(picked)}, 4.5, ink);
    for (int i = 0; i <= (nuclei ? 4 : 8); i++) {
        auto x = chart.left() + chart.width() * i / (nuclei ? 4 : 8);
        text(x, chart.bottom() + 18,
             nuclei ? fmt(std::round(t.frames.back().state.time) * i / 4., 1) : QString::number(i), 12, dim,
             550, 60, 1);
    }
}
} // namespace layers
