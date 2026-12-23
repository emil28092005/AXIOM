#include "viewer.hpp"
#include "matter/style.hpp"
#include <QPainterPath>

namespace layers {
using namespace matter;

void Viewer::renderScene() {
    snapshot.s.count = uint32_t(snapshot.bodies.size());
    lens.set(scene.size(), snapshot);
    auto res = scene.size() *
               std::min(display.gpu.software ? .91 : 1.32, 3020. / std::max(scene.width(), scene.height()));
    if (cache.isNull() || cache.size() != res)
        cache = display.draw(res, lens, snapshot);
    g->save();
    g->setClipRect(scene);
    g->drawImage(scene, cache);
}
void Viewer::scaleBar(double length) {
    const double len = lens.scale * length;
    line({24., bottom - 20.}, {24. + len, bottom - 20.}, ink, 1.3);
    for (double x : {24., 24. + len})
        line({x, bottom - 24.}, {x, bottom - 16.}, ink, 1.3);
    text(24, bottom - 38, fmt(length, length < 1. ? 1 : 0) + " Å", 12, ink, 600);
}
void Viewer::togglePath() {
    if (!rings.empty()) {
        rings.clear();
        running = false;
        changed();
        return;
    }
    if (!timeline || tab < Quantum || !sizeHere())
        return;
    if (timeline->page[tab].back().index != totals[tab] ||
        !fs::exists(current / (std::string(names[tab]) + ".axp"))) {
        notify("Полные пути доступны в конце этапа");
        return;
    }
    auto q = recall(current, tab);
    choose(tab);
    const auto &s = obs();
    require(q.beads() == s.P && norm(q.box.L - s.L) < 1.e-6 && std::abs(q.T - s.T) < 1.e-8,
            "Path snapshot mismatch");
    for (int i = 0; i < count; i++)
        require(norm(q.center(i) - s.r[i]) < 1.e-6, "Path centroid mismatch");
    if (!selection)
        selection = 1;
    local = false;
    planeIndex = -1;
    singlePath = true;
    pathIndex = 0;
    rings = std::move(q.positions);
    changed();
}
void Viewer::advancePath(int step) {
    pathIndex = (pathIndex + ringSize() + step) % ringSize();
    changed();
}
void Viewer::pathScene() {
    const int top = scene.top();
    const auto &sample = obs();
    snapshot = {};
    snapshot.c.material = AX_HYDROGEN;
    lens = camera;
    lens.color = Molecule;
    lens.chamber = false;
    const int P = ringSize();
    const int j = selection - 1;
    auto put = [&](int k, Vec p, int color) {
        ax_body b{};
        b.position = {p.x, -p.z, p.y};
        b.id = unsigned((k + 1) * 4 + color);
        snapshot.bodies.push_back(b);
        return b.id;
    };
    if (singlePath) {
        double radius = .12, maxEdge = .1;
        for (int p = 0; p < P; p++) {
            auto d = rings[p][j] - sample.r[j];
            radius = std::max(radius, norm(d));
            maxEdge = std::max(maxEdge, norm(rings[(p + 1) % P][j] - rings[p][j]));
            auto id = put(p, d, std::array{0, 2, 3, 1}[4 * p / P]);
            if (p == pathIndex)
                lens.selected = int(id);
        }
        snapshot.c.box = 1.86 * radius;
        snapshot.m.spacing = maxEdge * .62;
        lens.radii = float(radius * (P <= 32 ? .22 : .115) / snapshot.m.spacing);
        for (int p = 0; p < P; p++) {
            ax_hpair bond{};
            bond.bound = 1;
            bond.first = snapshot.bodies[p].id;
            bond.second = snapshot.bodies[(p + 1) % P].id;
            snapshot.pairs.push_back(bond);
        }
    } else {
        snapshot.c.box = std::max({sample.L.x, sample.L.y, sample.L.z});
        snapshot.m.spacing = 2.18;
        lens.color = Order;
        const auto &r = rings[pathIndex];
        Lattice a(sample.L, r);
        for (int i = 0; i < count; i++) {
            int id = int(put(i, image(r[i], sample.L), 0));
            if (i == j)
                lens.selected = id;
            snapshot.bodies.back().dense = a.state[i] != Phase::other;
            snapshot.bodies.back().ordered = a.state[i] == Phase::fcc;
        }
    }
    renderScene();
    text(22, top + 30, singlePath ? "Замкнутый путь H₂" : "Общий срез", 20, ink, 700);
    text(22, top + 58, QString("Молекула № %1   ·   %2 K").arg(selection).arg(fmt(sample.T)), 14, dim);
    if (singlePath) {
        auto at = lens.project(vec(snapshot.bodies[pathIndex].position)).toPointF() + scene.topLeft();
        double r = std::max(8.f, lens.projectedRadius(snapshot) + 4);
        g->setBrush(Qt::NoBrush);
        g->setPen(QPen(gold, 1.6));
        g->drawEllipse(at, r, r);
        auto c = lens.project({}).toPointF() + scene.topLeft();
        g->setPen(QPen(opacity(ink, 165), 1.2, Qt::DashLine));
        g->drawLine(at, c);
        line(c + QPointF(-5, 0), c + QPointF(5, 0), ink, 1.6);
        line(c + QPointF(0, -5), c + QPointF(0, 5), ink, 1.6);
        text(split - 21, bottom - 26, "+   Центроид", 14, dim, 600, 0, 2);
    } else {
        text(split - 21, bottom - 26, "Цвет по окружению на срезе", 14, dim, 600, 0, 2);
    }
    scaleBar(singlePath ? .5 : 2.);
    button(
        {split - 315, top + 17, 145, 34}, "Одна молекула",
        [this] {
            singlePath = true;
            changed();
        },
        "Все точки замкнутого пути", singlePath, 14);
    button(
        {split - 164, top + 17, 141, 34}, "Весь срез",
        [this] {
            singlePath = false;
            changed();
        },
        "96 молекул в одной точке мнимого времени", !singlePath, 14);
    g->restore();
}
void Viewer::pathInspector() {
    const int top = scene.top();
    const auto &s = obs();
    auto j = selection - 1;
    auto d = rings[pathIndex][j] - s.r[j];
    double r2 = 0;
    for (const auto &plane : rings)
        r2 += length2(plane[j] - s.r[j]);
    int x = split + 22, w = width() - split - 44;
    g->fillRect(split, top, width() - split, height() - top, panel);
    line({double(split), double(top)}, {double(split), double(height())}, border);
    int y = top + 36;
    text(x, y, "Мнимое время", 22, ink, 740, w);
    text(x, y + 30, "Координаты одного состояния равновесия", 14, dim, 400, w);
    y += 83;
    button({x, y - 18, 44, 36}, "‹", [this] { select(-1); }, "Предыдущая молекула   [Page Up]", false, 22);
    text(x + w / 2, y, QString("H₂   ·   № %1 из 96").arg(selection), 16, accent, 700, w - 95, 1);
    button(
        {x + w - 44, y - 18, 44, 36}, "›", [this] { select(1); }, "Следующая молекула   [Page Down]", false,
        22);
    int dy = std::clamp((height() - top - 205) / 12, 28, 42);
    auto divider = [&] {
        y += dy - 6;
        line({double(x), double(y)}, {double(x + w), double(y)}, border);
        y += dy - 4;
    };
    auto row = [&](QString key, QString value, QColor c = ink) {
        text(x, y, key, 14, dim, 400, int(w * .62));
        text(x + w, y, value, 15, c, 650, int(w * .39), 2);
        y += dy;
    };
    divider();
    row("Срез", QString("%1 из %2").arg(pathIndex + 1).arg(ringSize()), gold);
    row("До центроида", fmt(norm(d), 3) + " Å");
    row("Радиус пути H₂", fmt(std::sqrt(r2 / ringSize()), 3) + " Å", accent);
    row("По всему образцу", fmt(s.radius, 3) + " Å");
    const auto &b = timeline->source;
    row("Исходные ядра", QString("%1  ·  %2").arg(b.proton[2 * j]).arg(b.proton[2 * j + 1]));
    row("Метки электронов", QString("%1  ·  %2").arg(b.electron[2 * j]).arg(b.electron[2 * j + 1]));
    y -= dy / 2;
    divider();
    Lattice geometry(s.L, rings[pathIndex]);
    text(x, y, "Окружение на выбранном срезе", 15, ink, 660, w);
    y += dy - 3;
    int a = qRound(w * geometry.hcp / 96.), c = qRound(w * geometry.fcc / 96.);
    g->fillRect(x, y, w, 7, blue);
    g->fillRect(x, y, a, 7, accent);
    g->fillRect(x + a, y, c, 7, gold);
    y += 24;
    for (int k = 0; k < 3; k++) {
        int xx = x + (k == 0 ? 0 : k == 1 ? int(w * .30) : int(w * .60));
        dot({double(xx + 4), double(y)}, 4, k == 0 ? accent : k == 1 ? gold : blue);
        text(xx + 15, y,
             QStringList{"ГПУ ", "ГЦК ", "Другие "}[k] +
                 QString::number(k == 0   ? geometry.hcp
                                 : k == 1 ? geometry.fcc
                                          : count - geometry.hcp - geometry.fcc),
             13, ink, 560);
    }
    const int z = height() - 78;
    if (y < z - 45)
        text(x, z - 12, "Пробел запускает перебор срезов.", 14, dim, 500, w);
    button(
        {x, height() - 59, w, 38}, "К центроидам   ·   Esc",
        [this] {
            slices = false;
            togglePath();
        },
        "Вернуться к истории наблюдений", false, 14, true);
}
void Viewer::pathGraph() {
    const int P = ringSize();
    const int i = selection - 1;
    g->fillRect(0, bottom, split, height() - bottom, panel);
    line({0., double(bottom)}, {double(split), double(bottom)}, border);
    int y = bottom + 30;
    button(
        {20, y - 16, 129, 33}, running ? "Пауза" : "Перебор", [this] { play(); },
        "Перебирать срезы   [Пробел]", running);
    text(172, y, "Расстояние до центроида, Å", 15, ink, 600, split - 476);
    text(split - 149, y, QString("Срез %1 / %2").arg(pathIndex + 1).arg(P), 14, dim, 560, 144, 2);
    button(
        {split - 129, y - 16, 48, 33}, "←",
        [this] {
            running = false;
            advancePath(-1);
        },
        "Предыдущий срез");
    button(
        {split - 73, y - 16, 48, 33}, "→",
        [this] {
            running = false;
            advancePath(1);
        },
        "Следующий срез");
    chart = {55, bottom + 62, split - 83, height() - bottom - 86};
    std::vector<double> distance;
    for (const auto &v : rings)
        distance.push_back(norm(v[i] - obs().r[i]));
    const double upper =
        std::max(.2, std::ceil(5. * (*std::max_element(distance.begin(), distance.end()))) / 5);
    auto px = [&](int k) { return chart.x() + chart.width() * double(k) / (P - 1); };
    auto py = [&](double v) { return chart.y() + chart.height() * (1. - v / upper); };
    for (double v : {0., upper * .5, upper}) {
        text(36, int(py(v)), fmt(v, 1), 12, dim, 500, 40, 2);
        line({double(chart.x()), py(v)}, {double(chart.right()), py(v)}, border);
    }
    for (int k = 1; k < P; k++)
        line({px(k - 1), py(distance[k - 1])}, {px(k), py(distance[k])},
             std::array{accent, blue, QColor("#c795ff"), gold}[4 * k / P], 1.9);
    line({px(pathIndex), py(upper) - 5}, {px(pathIndex), py(0) + 4}, ink, 1.2);
    dot({px(pathIndex), py(distance[pathIndex])}, 5, gold);
}
} // namespace layers
