#include "detector.hpp"
#include "command.hpp"
#include "viewer.hpp"
#include "matter/style.hpp"
#include <QProcess>
#include <QFileInfo>
namespace layers {
using namespace matter;

Detector::Detector(const Chain &q, bool required) {
    const auto L = q.box.L;
    const auto r = q.centres();
    const int P = q.beads();
    // Keep the five reference lines for comparisons. The sixth follows the
    // brightest centroid peak in the first shell outside that fixed set.
    const auto peaks = scan(L, r);
    auto extra = std::find_if(peaks.begin(), peaks.end(), [&](const Peak &peak) {
        auto [h, k, l] = peak.h;
        return std::abs(l) <= 6 && std::find(lines.begin(), lines.begin() + fixed, Index{h, k, 0}) ==
                                    lines.begin() + fixed;
    });
    require(extra != peaks.end(), "No extra diffraction line");
    lines[fixed] = {extra->h[0], extra->h[1], 0};
    peakColumn = extra->h[2] + 6;
    auto program = qEnvironmentVariable("AXIOM_DETECTOR",
                                        QString::fromStdString((home() / "bin" / "detector-rt").string()));
    native = QFileInfo(program).isExecutable();
    if (required && !native)
        throw std::runtime_error("Missing native Rattle detector-rt");
    QByteArray result;
    if (native) {
        // Fixed-size packets in little-endian order, no scene transformations.
        QByteArray data;
        auto put = [&](auto &value) { data.append(reinterpret_cast<const char *>(&value), sizeof(value)); };
        for (auto ray : lines)
            for (int b = -1; b < P; b++) {
                double h = ray[0], k = ray[1];
                put(L);
                put(h);
                put(k);
                put(b < 0 ? r : q.positions[b]);
            }
        QProcess worker;
        worker.start(program, QStringList{});
        require(worker.waitForStarted(5000) && worker.write(data) == data.size(),
                "Cannot start Rattle detector");
        worker.closeWriteChannel();
        require(worker.waitForFinished(30000) && worker.exitStatus() == QProcess::NormalExit &&
                    worker.exitCode() == 0,
                "Detector process failed");
        result = worker.readAllStandardOutput();
        require(result.size() == qsizetype(sizeof(double) * 13 * lines.size() * (P + 1)),
                "Detector output size mismatch");
    }
    int offset = 0;
    for (int k = 0; k < int(lines.size()); k++) {
        for (int b = -1; b < P; b++)
            for (int j = 0; j < 13; j++) {
                const double cpp = scatter(L, b < 0 ? r : q.positions[b], direction(k, j));
                double value = cpp;
                if (native) {
                    std::memcpy(&value, result.constData() + offset, sizeof(value));
                    offset += sizeof(value);
                    require(between(value, 0., 1.00000000001), "Invalid scattering intensity");
                    maxError = std::max(maxError, std::abs(value - cpp));
                }
                auto &m = strips[k][j];
                if (b < 0)
                    m.centre = value;
                else {
                    auto delta = value - m.average;
                    m.average += delta / (b + 1.);
                    m.spread += delta * (value - m.average);
                }
            }
        for (auto &m : strips[k])
            m.spread = std::sqrt(std::max(0., m.spread / P));
    }
    require(maxError < 1.e-10, "Rattle detector disagrees with scattering sum");
    select(extra == peaks.begin() ? fixed : 0);
}
void Detector::write(std::ostream &out, bool adaptive) const {
    out << std::setprecision(16) << "h,k,l,centroid_intensity,mean_slice_intensity,slice_stddev\n";
    for (int k = 0; k < (adaptive ? int(lines.size()) : fixed); k++)
        for (int i = 0; i < 13; i++) {
            auto h = direction(k, i);
            auto m = strips[k][i];
            out << h[0] << ',' << h[1] << ',' << h[2] << ',' << m.centre << ',' << m.average << ','
                << m.spread << '\n';
        }
}
int scanFile(const fs::path &file, bool adaptive) {
    int stage;
    auto q = Checkpoint{}.restore(file, stage);
    Detector result(q, true);
    result.write(std::cout, adaptive);
    std::cerr << "Rattle   " << q.beads() << " slices   max |error| " << result.maxError << '\n';
    return 0;
}
void Viewer::diffraction() {
    if (pattern || awaiting) {
        pattern.reset();
        awaiting = false;
        changed();
        return;
    }
    if (!timeline || tab < Search || !sizeHere())
        return;
    if (timeline->page[tab].back().index != totals[tab] ||
        !fs::exists(current / (std::string(names[tab]) + ".axp"))) {
        notify("Измерение доступно в конце этапа");
        return;
    }
    choose(tab);
    planeIndex = -1;
    selection = 0;
    local = false;
    byLayer = false;
    slices = false;
    // Keep the interface responsive on slower processors. Only a
    // finished observation can be scanned. Playback cancels the request.
    auto cached = stored.find({current, tab});
    if (cached != stored.end()) {
        pattern = cached->second;
        changed();
        return;
    }
    awaiting = true;
    if (pending.valid())
        return;
    measuring = current;
    measuringStage = tab;
    pending = std::async(std::launch::async,
                         [dir = current, stage = tab] { return Detector(recall(dir, stage)); });
    if (!clock.isActive())
        signalReady();
}
void Viewer::signalReady() {
    bool wanted = awaiting;
    awaiting = false;
    auto scan = pending.get();
    if (stored.size() >= 48)
        stored.clear();
    stored.insert_or_assign({measuring, measuringStage}, scan);
    if (wanted) {
        if (current == measuring && tab == measuringStage)
            pattern = scan;
        else
            diffraction();
        changed();
    }
}
void Viewer::cursor(int delta) {
    if (pattern)
        pattern->column = (pattern->column + delta + 13) % 13;
    update();
}
void Viewer::signalGraph() {
    const auto &d = *pattern;
    g->fillRect(0, bottom, split, height() - bottom, panel);
    line({0., double(bottom)}, {double(split), double(bottom)}, border);
    int y = bottom + 25;
    text(22, y, "Дифракция", 16, ink, 740);
    dot({164., double(y)}, 5, blue);
    text(177, y, "Центроиды", 13, dim, 600);
    dot({288., double(y)}, 5, accent);
    text(301, y, "Среднее по срезам", 13, dim, 600);
    text(split - 24, y, "Индекс l", 14, dim, 600, 92, 2);
    chart = {55, bottom + 52, split - 83, height() - bottom - 86};
    auto py = [&](double v) { return chart.bottom() - chart.height() * v; };
    auto dx = chart.width() / 13.;
    for (double v : {0., .5, 1.}) {
        text(36, int(py(v)), fmt(v, int(v == .5)), 12, dim, 500, 40, 2);
        line({double(chart.x()), py(v)}, {double(chart.right()), py(v)}, border);
    }
    for (int k = 0; k < 13; k++) {
        auto m = d.strips[d.row][k];
        double x = chart.left() + dx * (k + .5);
        if (k == d.column)
            rectFill({int(x - .45 * dx), chart.y() - 7, int(.90 * dx), chart.height() + 34},
                     opacity(accent, 17), opacity(accent, 125), 6);
        for (int j : {0, 1}) {
            double h = std::max(1., chart.height() * (j ? m.average : m.centre));
            g->fillRect(QRectF(x + (j ? .03 : -.30) * dx, chart.bottom() - h, .27 * dx, h),
                        j ? accent : blue);
        }
        text(qRound(x), chart.bottom() + 17, QString::number(k - 6), 13, k == d.column ? accent : dim, 600,
             0, 1);
    }
}
void Viewer::signalInspector() {
    auto &d = *pattern;
    int x = split + 22, w = width() - split - 44;
    g->fillRect(split, scene.top(), width() - split, height() - scene.top(), panel);
    line({double(split), double(scene.top())}, {double(split), double(height())}, border);
    int y = scene.top() + 36;
    text(x, y, d.native ? "Детектор   /   Rattle" : "Детектор   /   C++", 22, ink, 740, w);
    text(x, y + 30, "Линия (h, k, l) в обратной решётке", 14, dim, 400, w);
    y += 63;
    int step = (w + 6) / 3;
    for (int i = 0; i < int(d.lines.size()); i++) {
        auto v = d.lines[i];
        button(
            {x + (i % 3) * step, y + (i / 3) * 40, step - 6, 34}, QString(i == Detector::fixed ? "✦ %1, %2, l" : "%1, %2, l").arg(v[0]).arg(v[1]),
            [this, i] {
                pattern->select(i);
                update();
            },
            i == Detector::fixed ? "Самый сильный пик центроидов вне пяти исходных линий   [↑ ↓]"
                                 : "Выбрать линию сканирования   [↑ ↓]",
            d.row == i, 14);
    }
    y += 109;
    auto h = d.direction();
    auto m = d.chosen();
    Vec L = obs().L;
    double q = 2 * pi * norm(parts({double(h[0]), double(h[1]), double(h[2])}, L));
    button({x, y - 18, 44, 36}, "‹", [this] { cursor(-1); }, "Предыдущий индекс   [←]", false, 22);
    text(x + w / 2, y, QString("(%1, %2, %3)").arg(h[0]).arg(h[1]).arg(h[2]), 18, ink, 710, w - 95, 1);
    button({x + w - 44, y - 18, 44, 36}, "›", [this] { cursor(1); }, "Следующий индекс   [→]", false, 22);
    int dy = std::clamp((height() - scene.top() - 316) / 9, 27, 42);
    auto divider = [&] {
        y += dy + 4;
        line({double(x), double(y)}, {double(x + w), double(y)}, border);
        y += dy - 2;
    };
    auto row = [&](QString key, QString value, QColor c = ink) {
        text(x, y, key, 14, dim, 400, int(w * .59));
        text(x + w, y, value, 15, c, 650, int(w * .40), 2);
        y += dy;
    };
    divider();
    row("Волновое число", fmt(q, 3) + " Å⁻¹");
    row("Период", q == 0 ? "—" : fmt(2 * pi / q, 3) + " Å");
    row("Центроиды", fmt(m.centre, 4), blue);
    row("Среднее по срезам", fmt(m.average, 4), accent);
    row("Отклонение σ", fmt(m.spread, 4));
    row("Срезов", QString::number(obs().P));
    if (y < height() - 123) {
        y -= dy - 4;
        divider();
        auto a = analyze(obs().L, obs().r);
        row("Смещения слоёв", a.pattern == "------" ? "—" : QString::fromStdString(a.pattern), gold);
        if (d.native && y < height() - 85)
            row("Разница с C++", QString::number(d.maxError, 'g', 2));
    }
    button(
        {x, height() - 59, w, 38}, "К истории   ·   Esc", [this] { diffraction(); },
        "Вернуться к истории наблюдений", false, 14, true);
}
} // namespace layers
