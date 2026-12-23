#include "window.hpp"
#include "style.hpp"
#include "../spectrum.h"
#include <QFileDialog>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextStream>
#include <random>

namespace matter {
// The condensed calculation resolves molecular centres. This is a separate
// conditional observation of an isolated H2, not an update to any PIMC ring.
struct Window::Microscope {
    Hydrogen h;
    Spectrum spectrum{h};
    Renderer renderer;
    Spectrum::Wave probability{}, cdf{};
    double mean = 0, rms = 0, lower = 0, upper = 0, modal = 0, peak = 0;
    ax_hpair original{};
    double sourceTime = 0;
    std::mt19937_64 random{49173}; // independent of the crystal generator
    QImage field;
    Microscope() {
        h.setHigh(true);
        probability = Spectrum::density(spectrum.curves[3].eigen[0], 0, false, 0.);
        for (int i = 0; i < Spectrum::n; ++i) {
            double r = .25 + Spectrum::dx * i;
            mean += r * probability[i] * Spectrum::dx;
            rms += r * r * probability[i] * Spectrum::dx;
            if (probability[i] > peak) {
                modal = r;
                peak = probability[i];
            }
            if (i)
                cdf[i] = cdf[i - 1] + .5 * (probability[i - 1] + probability[i]) * Spectrum::dx;
        }
        rms = std::sqrt(rms - mean * mean);
        lower = quantile(.025);
        upper = quantile(.975);
    }
    double quantile(double u) const {
        auto up = std::lower_bound(cdf.begin(), cdf.end(), u * cdf.back());
        int i = std::clamp(int(up - cdf.begin()) - 1, 0, Spectrum::n - 2);
        // Invert the integral of a piecewise linear, non-negative density.
        double a = probability[i], b = probability[i + 1] - a;
        double area = (u * cdf.back() - cdf[i]) / Spectrum::dx;
        double d = a + std::sqrt(std::max(0., a * a + 2 * b * area));
        return .25 + Spectrum::dx * (i + (d > 0 ? std::clamp(2 * area / d, 0., 1.) : 0.));
    }
};
void Window::enterBond(int molecule) {
    auto &b = solid;
    if (b.running)
        switchSolid();
    if (!scope)
        scope = std::make_shared<Microscope>();
    auto &m = *scope;
    int which = std::clamp(molecule ? molecule : b.select, 1, 32);
    const auto &cell = b.sources[(which - 1) / 4];
    m.original = {};
    if (!cell.bytes.isEmpty()) {
        auto src = empty();
        restore(src.get(), cell.bytes);
        ax_stats end{};
        check(ax_observe(src.get(), &end));
        m.sourceTime = end.time;
        ax_hpair pairs[AX_MAX_H_PAIRS]{};
        uint32_t count = 0;
        check(ax_pairs(src.get(), pairs, AX_MAX_H_PAIRS, &count));
        int index = 0;
        for (uint32_t j = 0; j < count; ++j) {
            if (pairs[j].bound && index++ == (which - 1) % 4)
                m.original = pairs[j];
        }
        const auto &q = b.trace[b.current].state;
        int offset = 8 * ((which - 1) / 4);
        if (!m.original.bound || q.proton[2 * which - 2] != m.original.first + offset ||
            q.proton[2 * which - 1] != m.original.second + offset)
            throw std::runtime_error("История исходной пары не совпала");
    }
    b.select = which;
    if (!b.inside) {
        b.bondYaw = b.bondPitch = 0;
        b.bondLength = m.mean;
    }
    b.inside = true;
    b.rotating = b.movingR = false;
    b.dirty = true;
    notice.clear();
    update();
}
void Window::leaveBond() {
    solid.inside = solid.movingR = solid.rotating = false;
    solid.dirty = true;
    notice.clear();
    update();
}
void Window::changeBondDistance(double r) {
    solid.bondLength = std::clamp(r, .4, 1.2);
    solid.dirty = true;
    update();
}
void Window::dragBond(int x) {
    auto a = solid.distancePlot;
    changeBondDistance(.4 + .8 * (x - a.left()) / std::max(1, a.width()));
}
void Window::sampleBond() {
    // The probability outside the plotted interval is tiny but nonzero.
    // Keep an actual draw even when it falls beyond the view.
    solid.bondLength = scope->quantile(std::generate_canonical<double, 53>(scope->random));
    solid.dirty = true;
    update();
}
void Window::drawBond() {
    int W = width(), H = height(), L = W - side;
    auto &b = solid;
    auto &m = *scope;
    auto &h = m.h;
    const int lower = H - std::clamp(H / 4, 190, 258);
    const QRect a(0, top, L, lower - top);
    b.field = a;
    p->fillRect(0, 0, W, top, panel);
    rule(0, top - 1, W, top - 1, border);
    icon(38, 31, "atom", accent, 33);
    label(67, 30, "AXIOM", 21, ink, 750);
    rule(158, 18, 158, 43, border);
    button(
        {178, 13, 143, 36}, "К образцу", [this] { leaveBond(); }, false,
        "Вернуться к тем же 32 молекулам   [Esc]", "bond-back", "back");
    label(343, 31, "Внутри H₂", 16, accent, 610);
    button(
        {W - 388, 13, 245, 36}, "Распределение  ·  CSV", [this] { exportBond(); }, false,
        "Плотность вероятности расстояния между ядрами   [Ctrl+S]", "bond-save");
    button(
        {W - 135, 13, 114, 36}, "Снимок", [this] { files(6); }, false, "Сохранить PNG   [S]", "shot",
        "camera");

    const double scale = a.height() / 8.;
    auto resolution =
        a.size() * std::min(m.renderer.software ? .9 : 1.18, 2960. / std::max(a.width(), a.height()));
    if (b.dirty || m.field.size() != resolution) {
        float aa = float(resolution.height()) / a.height();
        h.place(b.bondLength);
        auto &g = h.grid[0];
        std::vector<Ball> input{
            {float(h.r / (2 * h.a0)), float(h.gCoeff()), float(h.uCoeff()), .9f, float(b.sliced), 0, 1, 0},
            {float(g[8]), float(g[9]), float(g[10]), 1, 6.f * aa, 1, 0, 0}};
        Camera cam{resolution.width(), resolution.height(),     0, -1, float(scale * aa), float(b.bondPitch),
                   float(b.bondYaw),   b.difference ? 6.f : 5.f};
        m.field = m.renderer.draw(cam, input, &h.accurate->field(h.r, false)).copy();
        b.dirty = false;
    }
    p->drawImage(a, m.field);
    label(22, top + 29, "Электронная плотность", 21, ink, 700);
    label(22, top + 56, "FCI  /  cc-pVQZ    ·    синглет", 13, dim, 510);
    auto mode = [&](int i, QString name, int x, int w) {
        button(
            {x, top + 19, w, 34}, name,
            [this, i] {
                solid.difference = i == 1;
                solid.dirty = true;
            },
            b.difference == bool(i),
            i ? "Плотность за вычетом плотностей двух свободных H" : "Полная плотность двух электронов",
            "bond-mode" + QString::number(i));
    };
    mode(0, "Сумма", L - 316, 80);
    mode(1, "Разность", L - 231, 101);
    button(
        {L - 125, top + 19, 104, 34}, "Сечение",
        [this] {
            solid.sliced = !solid.sliced;
            solid.dirty = true;
        },
        b.sliced, "Плоскость через центр пары вместо проекции", "bond-slice");

    const int cx = L / 2, cy = a.center().y();
    if (std::abs(b.bondYaw) < .04 && std::abs(b.bondPitch) < .04) {
        double d = b.bondLength * .5 * scale / h.a0;
        int v = cy + qRound(2.14 * scale);
        int x = qRound(cx - d), y = qRound(cx + d);
        rule(x, v, y, v, dim);
        rule(x, v - 5, x, v + 5, dim);
        rule(y, v - 5, y, v + 5, dim);
        text({cx - 78, v + 4, 156, 25}, fmt(b.bondLength, 4) + " Å", 14, ink, 600, Qt::AlignCenter);
    }
    button(
        {20, lower - 52, 128, 34}, "Вид сбоку",
        [this] {
            solid.bondPitch = solid.bondYaw = 0;
            solid.dirty = true;
        },
        false, "Вернуть исходную ориентацию", "bond-home", "reset");
    if (b.difference) {
        right(L - 146, lower - 36, "Прирост", 13, accent, 600, 156);
        right(L - 22, lower - 36, "Убыль", 13, rose, 600, 112);
    } else {
        right(L - 22, lower - 36, "Одна ориентация    ·    вращение мышью", 13, dim, 490, 390);
    }
    bondPanel({L, top, side, H - top});
    bondPlot({0, lower, L, H - lower});
}
void Window::bondPanel(QRect a) {
    auto &b = solid;
    auto &m = *scope;
    auto &q = b.trace[b.current].state;
    int L = a.left(), x = L + 21, z = a.right() - 20, w = z - x;
    p->fillRect(a, panel);
    rule(L, top, L, height(), border);
    QRect rr(x, top, w, a.height());
    int y = top + 30;
    label(x, y, QString("Молекула %1 / 32").arg(b.select), 17, ink, 710);
    button(
        {z - 82, y - 16, 38, 32}, "‹", [this] { enterBond(1 + (solid.select + 30) % 32); }, false,
        "Предыдущая молекула   [PgUp]", "prev-bond", {}, false, 22);
    button(
        {z - 38, y - 16, 38, 32}, "›", [this] { enterBond(1 + solid.select % 32); }, false,
        "Следующая молекула   [PgDn]", "next-bond", {}, false, 22);
    y += 39;
    label(x, y, "Происхождение", 14, accent, 600);
    const int group = (b.select - 1) / 4;
    if (q.traced) {
        right(z, y, QString("Ячейка %1 / 8").arg(group + 1), 13, dim, 540);
        for (int i = 0; i < 2; ++i) {
            y += 28;
            int k = 2 * (b.select - 1) + i;
            QString desc = QString("p⁺ %1").arg(q.proton[k]);
            if (q.electron[k])
                desc += QString("   +   e⁻ %1").arg(q.electron[k]);
            label(x, y, desc, 15, ink, 630);
            auto t = b.sources[group].photons[(q.proton[k] - 1) % 8];
            if (t.emission && t.proton + 8 * group == q.proton[k] &&
                t.electron + 8 * group == q.electron[k]) {
                right(z, y, "γ   " + fmt(t.photon_eV, 4) + " эВ", 14, gold, 610, 141);
                hit({x, y - 13, w, 26}, {},
                    QString("При захвате испущен фотон, длина волны %1 нм").arg(fmt(t.wavelength_nm, 4)));
            }
        }
        y += 30;
        if (m.original.bound)
            row(rr, y, "Пара при " + fmt(m.sourceTime, 0) + " фс", fmt(m.original.distance, 4) + " Å", ink);
        else
            label(x, y, "Открыта выборка AXQ", 13, soft);
    } else {
        y += 24;
        body({x, y, w, 72}, "Расчёт без истории газовых ячеек. Общий центр и путь молекулы сохранены.", 13,
             dim);
        y += 62;
    }
    y += 21;
    rule(x, y, z, y, border);
    y += 27;
    label(x, y, "Состояние ядер", 15, ink, 660);
    right(z, y, "v = 0    J = 0", 13, accent, 650);
    const auto &curve = m.spectrum.curves[3];
    int dy = height() < 800 ? 25 : 29;
    row(rr, y += dy, "Среднее R", fmt(m.mean, 4) + " Å", ink);
    row(rr, y += dy, "Отклонение σ", fmt(m.rms, 4) + " Å", ink);
    row(rr, y += dy, "Интервал 95 %", fmt(m.lower, 3) + " – " + fmt(m.upper, 3) + " Å", ink);
    row(rr, y += dy, "Нулевая энергия", fmt(curve.eigen[0][0].energy + curve.depth, 4) + " эВ", ink);
    row(rr, y += dy, "Переход 0 → 1", fmt(curve.waveNumber(0), 2) + " см⁻¹", ink);
    y += 22;
    rule(x, y, z, y, border);
    y += 28;
    label(x, y, "Выбрано R", 15, ink, 640);
    right(z, y, fmt(b.bondLength, 4) + " Å", 19, accent, 690);
    row(rr, y += dy, "Энергия U(R)", fmt(m.h.potential(), 4) + " эВ", ink);
    hit({x, y - 12, w, 24}, {},
        "Электронная энергия с отталкиванием ядер относительно разделённых атомов H.");
    row(rr, y += dy, "Между ядрами", fmt(m.h.density(0, 0, 0, false), 4) + " e/Å³", ink);
    hit({x, y - 12, w, 24}, {}, "Полная электронная плотность в середине связи.");
    y += 25;
    body({x, y, w, height() - y - 16},
         "Внутреннее состояние свободной H₂ рассчитано отдельно. Поворот и выбор R не меняют образец. Номера "
         "электронов обозначают события захвата.",
         height() < 800 ? 12 : 13, dim);
}
void Window::bondPlot(QRect a) {
    auto &b = solid;
    auto &m = *scope;
    int w = a.width(), y = a.top(), base = height() - 78, high = y + 42;
    p->fillRect(a, panel);
    rule(0, y, w, y, border);
    label(22, y + 21, "Расстояние между ядрами", 15, ink, 660);
    right(w - 23, y + 21, "Плотность вероятности  |u(R)|²    ·    Å⁻¹", 13, dim, 520, 391);
    const int l = 50, r = w - 25;
    auto px = [&](double v) { return l + (r - l) * (v - .4) / .8; };
    auto py = [&](double value) { return base - (base - high) * value / (m.peak * 1.04); };
    b.distancePlot = {l, high, r - l, base - high};
    for (double v : {0., 2., 4.}) {
        rule(l, int(py(v)), r, int(py(v)), border);
        right(l - 10, int(py(v)), fmt(v, 0), 12, soft, 510, 36);
    }
    for (int i = 0; i < 9; ++i) {
        auto x = int(px(.4 + .1 * i));
        rule(x, high, x, base, border);
        text({x - 20, base + 2, 40, 20}, fmt(.4 + i * .1, 1), 12, dim, 500, Qt::AlignCenter);
    }
    QPainterPath line;
    for (int i = 15; i <= 95; ++i) {
        QPointF point(px(.25 + .01 * i), py(m.probability[i]));
        if (i == 15)
            line.moveTo(point);
        else
            line.lineTo(point);
    }
    QPainterPath fill = line;
    fill.lineTo(r, base);
    fill.lineTo(l, base);
    fill.closeSubpath();
    p->fillPath(fill, opacity(accent, 17));
    p->save();
    p->setClipRect(QRectF(px(m.lower), high, px(m.upper) - px(m.lower), base - high));
    p->fillPath(fill, opacity(accent, 39));
    p->restore();
    p->strokePath(line, QPen(accent, 2));
    int pos = qRound(px(std::clamp(b.bondLength, .4, 1.2)));
    auto i = std::clamp(qRound((b.bondLength - .25) * 100), 0, 500);
    rule(pos, high, pos, base, gold, 1.7);
    dot(pos, qRound(py(m.probability[i])), 4.5, gold);
    hit(
        b.distancePlot.adjusted(-2, -4, 2, 7),
        [this] {
            solid.movingR = true;
            dragBond(mouse.x());
        },
        "Перетащите метку. Закрашенная область содержит 95 % вероятности.    [← / →]", "bond-plot");
    int cy = height() - 46;
    button(
        {20, cy, 160, 33}, "Измерить R", [this] { sampleBond(); }, false,
        "Случайная выборка по |u(R)|²   [Пробел]", "sample-bond", {}, true);
    button(
        {188, cy, 124, 33}, "Среднее", [this] { changeBondDistance(scope->mean); }, false,
        "Среднее по распределению", "mean-bond");
    button(
        {320, cy, 141, 33}, "Минимум U", [this] { changeBondDistance(scope->spectrum.curves[3].re); }, false,
        "Равновесное расстояние при неподвижных ядрах", "minimum-bond");
    right(w - 23, cy + 17, m.spectrum.backend + "   /   Vulkan", 13, soft, 520, 189);
}
void Window::saveBond(const QString &path) const {
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        throw std::runtime_error("Не удалось открыть файл");
    const auto &m = *scope;
    QTextStream out(&f);
    out.setLocale(QLocale::c());
    out.setRealNumberPrecision(17);
    const auto &data = solid.trace[solid.current].state;
    int k = 2 * (solid.select - 1);
    out << "molecule,proton_a,proton_b,R_A,U_eV,u0_per_sqrt_A,probability_per_A,cdf,midpoint_e_per_A3\n";
    for (int i = 0; i < Spectrum::n; ++i) {
        double r = .25 + .01 * i;
        const auto &bond = m.spectrum.curves[3];
        out << solid.select << ',' << data.proton[k] << ',' << data.proton[k + 1] << ',' << r << ','
            << bond.potential[i] << ',' << bond.eigen[0][0].u[i] << ',' << m.probability[i] << ',' << m.cdf[i]
            << ',' << m.h.accurate->values[i][2] / std::pow(Hydrogen::a0, 3) << '\n';
    }
    out.flush();
    if (out.status() != QTextStream::Ok || !f.commit())
        throw std::runtime_error("Ошибка записи распределения");
}
void Window::exportBond() {
    auto path = QFileDialog::getSaveFileName(
        this, "Распределение R",
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/AXIOM-bond.csv",
        "CSV (*.csv)");
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += ".csv";
    saveBond(path);
    alert("Данные о связи сохранены");
}
} // namespace matter
