// Quantum pages share the Vulkan surface, fonts and controls of the water lab.
// Page 0 is the original water experiment. Page 1 shows H; page 2 shows H2.
Hydrogen h;
int page = 0, orbital = 3, qDrag = -1, qSpeed = 1;
bool section = false, showSigns = true, showNuclei = true, difference = false, rotating = false;
double gain = 1, phi = .28, theta = 0, qZoom = 1, slice = 0, probeR = 2.;
QRect qPlot, qSlider[3];
QPointF qOrigin;
double qScale = 0;
QImage qImage;
bool qDirty = true;
#include "collision_view.inc"
#include "spectrum_view.inc"
#include "electron_view.inc"
void setQuality(bool value) {
    if (value == h.high)
        return;
    bool resting = (!h.launched && !h.triplet && std::abs(h.r - h.minimum) < 1.e-5);
    h.setHigh(value);
    if (resting)
        h.place(h.minimum);
    paths[0].clear();
    paths[1].clear();
    if (twin)
        openTwin();
    redrawQ();
}
void redrawQ() {
    qDirty = true;
    update();
}
double lengthScale() const {
    return page == 2 ? 9.6 : std::array{0., 7.6, 21., 22., 43., 15.}[orbital];
}
double graphMax() const {
    return page == 2 ? h.maxR : std::array{0., 6., 16., 16., 28., 16.}[orbital];
}
double peakRadius() const {
    return std::array{0., 1., 3. + sqrt(5.), 4., 9., 1.}[orbital];
}
QString orbitalName() const {
    return QStringList{"", "1s", "2s", "2pₓ", "3dₓᵧ", "1s + 2pₓ"}[orbital];
}
void qHome() {
    phi = page == 2 || electronPacket() ? 0. : .28;
    theta = 0;
    qZoom = 1;
    slice = 0;
    rotating = false;
    redrawQ();
}
void setPage(int n) {
    if (twin)
        exitTwin();
    if (page == n)
        return;
    if (n == 3 && !vib) {
        try {
            vib = std::make_unique<Spectrum>(h);
        } catch (const std::exception &e) {
            if (!interactive)
                throw;
            notify("Ошибка расчёта колебаний");
            std::fprintf(stderr, "%s\n", e.what());
            return;
        }
    }
    vPlaying = false;
    if (n == 4 && !studio)
        studio = std::make_unique<chem::Workshop>();
    stDrag = -1;
    stDirty = true;
    page = n;
    help = analyzing = false;
    drag = qDrag = -1;
    h.moving = false;
    toast.clear();
    section = false;
    gain = 1;
    if (page == 0 || page == 4) {
        refresh();
        return;
    }
    qHome();
}
void tabs() {
    int xx = 186;
    for (int i : {1, 2, 3, 0, 4}) {
        int w = std::array{76, 88, 120, 108, 115}[i];
        button(
            {xx, 14, w, 34}, QStringList{"Вода", "Атом H", "Молекула H₂", "Колебания", "Мастерская"}[i],
            [this, i] { setPage(i); }, page == i,
            QStringList{"Молекулярная динамика  [3]", "Орбитали водорода  [1]", "Образование связи  [2]",
                        "Уровни энергии и изотопы  [4]", "Своя молекула  [5]"}[i],
            13);
        xx += w + 7;
    }
}
void qBar(int id, int x, int y, int w, double t, QColor c = highlight) {
    qSlider[id] = {x, y - 11, w, 23};
    int pos = x + qRound(w * std::clamp(t, 0., 1.));
    rule(x, y, x + w, y, line, 4);
    rule(x, y, pos, y, c, 4);
    dot(pos, y, 7, c);
    dot(pos, y, 3, panel);
}
void qValue(int x, int y, QString key, QString val, QColor color = ink) {
    label(x, y, key, 13, muted);
    right(width() - 23, y, val, 14, color, 600);
}
void setOrbital(int n) {
    electronPhase = 0;
    electronPlaying = n == 5;
    interference = false;
    orbital = n;
    probeR = peakRadius();
    slice = 0;
    gain = 1;
    qHome();
}
void qSelect(int id, int x) {
    auto b = id == 3 ? qPlot : qSlider[id];
    double t = std::clamp((x - b.left()) / double(b.width() - 1), 0., 1.);
    if (id == 0 || id == 3) {
        if (electronPacket())
            selectPhase(t);
        else if (page == 2)
            h.place(h.minR + (h.maxR - h.minR) * t);
        else
            probeR = graphMax() * t;
    }
    if (id == 1)
        gain = pow(2., 6 * t - 3.);
    if (id == 2)
        slice = lengthScale() * .34 * (2 * t - 1.);
    redrawQ();
}
void qControls() {
    int l = width() - side, x = l + 22, r = width() - 23, w = r - x;
    pen->fillRect(l, 62, side, height() - 62, panel);
    rule(l, 62, l, height());
    for (auto &sli : qSlider)
        sli = QRect();
    int gap = std::clamp((height() - 730) / 5, 0, 54);
    int y = 94;
    if (page == 1) {
        label(x, y, "Орбиталь", 17, ink, 650);
        button(
            {r - 149, y - 15, 149, 30}, "Пакет  1s + 2pₓ", [this] { setOrbital(5); }, electronPacket(),
            "Когерентная суперпозиция  [P]", 13);
        int j = 0;
        for (auto t : QStringList{"1s", "2s", "2pₓ", "3dₓᵧ"}) {
            int k = j + 1;
            button({x + j * 75, y + 24, 69, 36}, t, [this, k] { setOrbital(k); }, orbital == k, "", 15);
            ++j;
        }
        y += 87;
        if (electronPacket())
            electronControls(x, y, r, w, gap);
        else {
            int n = orbital == 1 ? 1 : orbital == 4 ? 3 : 2;
            qValue(x, y, "Квантовые числа",
                   QString("n = %1     ℓ = %2").arg(n).arg(std::max(0, orbital - 2)));
            qValue(x, y + 28, "Энергия", number(h.grid[0][14] / (n * n), 4) + " эВ", highlight);
            qValue(x, y + 56, "Радиальных узлов", orbital == 2 ? "1" : "0");
            y += 82 + gap;
            rule(x, y, r, y);
            y += 28;
            label(x, y, "Радиальная вероятность", 15, ink, 650);
            qValue(x, y + 33, "Радиус", number(probeR, 2) + " a₀");
            qBar(0, x, y + 56, w, probeR / graphMax());
            qValue(x, y + 84, "P(r)", number(h.probability(orbital, probeR), 4) + " a₀⁻¹");
            qValue(x, y + 111, "Внутри сферы", number(100 * cumulative(), 2) + " %", highlight);
            button(
                {x, y + 134, w, 31}, "К максимуму P(r)",
                [this] {
                    probeR = peakRadius();
                    redrawQ();
                },
                false, "Наиболее вероятный радиус");
            y += 188 + gap;
        }
    } else {
        label(x, y, "Электронное состояние", 16, ink, 650);
        for (int j = 0; j < 2; ++j) {
            button(
                {x + 151 * j, y + 23, 143, 34}, j ? "Триплет" : "Синглет",
                [this, j] {
                    if (h.triplet != bool(j)) {
                        h.triplet = j;
                        h.place(h.r);
                        redrawQ();
                    }
                },
                h.triplet == bool(j), j ? "Суммарный спин 1" : "Суммарный спин 0");
        }
        y += 85;
        qValue(x, y, "Расстояние H–H", number(h.r, 3) + " Å", highlight);
        qBar(0, x, y + 23, w, (h.r - h.minR) / (h.maxR - h.minR));
        button(
            {x, y + 44, 143, 32}, "Развести",
            [this] {
                h.place(3.2);
                redrawQ();
            },
            false, "Исходная дистанция 3,2 Å");
        button(
            {x + 151, y + 44, 143, 32}, "Минимум U",
            [this] {
                h.triplet = false;
                h.place(h.minimum);
                redrawQ();
            },
            false, "Минимум синглетной кривой");
        y += 99 + gap;
        rule(x, y, r, y);
        y += 29;
        label(x, y, "Отвод энергии", 14, ink, 600);
        button(
            {r - 175, y - 15, 96, 30}, "Два опыта", [this] { openTwin(); }, false,
            "Две траектории с общей шкалой времени  [C]", 12);
        button(
            {r - 71, y - 15, 71, 30}, h.bath ? "Вкл" : "Выкл",
            [this] {
                h.bath = !h.bath;
                update();
            },
            h.bath, "Внешнее затухание вблизи ямы  [T]");
        qValue(x, y + 36, "Кинетическая", number(h.kinetic(), 3) + " эВ");
        qValue(x, y + 64, "Отведено", number(h.released, 3) + " эВ", gold);
        qValue(x, y + 92, "Сила вдоль H–H", number(h.force(), 3) + " эВ/Å");
        qValue(x, y + 120, "ρ посередине", number(h.density(0, 0, 0, false), 4) + " e/Å³", highlight);
        y += 146 + gap;
    }
    rule(x, y, r, y);
    y += 28;
    label(x, y, "Отображение", 16, ink, 650);
    button(
        {x, y + 22, 143, 32}, "Проекция",
        [this] {
            section = false;
            redrawQ();
        },
        !section, "Плотность вдоль луча");
    button(
        {x + 151, y + 22, 143, 32}, "Сечение",
        [this] {
            section = true;
            redrawQ();
        },
        section, "Плоский срез плотности  [S]");
    y += 78;
    label(x, y,
          electronPacket() ? "Вклад интерференции"
          : page == 1      ? "Знак волновой функции"
                           : "Разность плотностей",
          13, muted);
    bool enabled = electronPacket() ? interference : page == 1 ? showSigns : difference;
    button(
        {r - 65, y - 14, 65, 28}, enabled ? "Вкл" : "Выкл",
        [this] {
            if (electronPacket())
                interference = !interference;
            else if (page == 1)
                showSigns = !showSigns;
            else
                difference = !difference;
            redrawQ();
        },
        enabled,
        electronPacket() ? "Разность с некогерентной смесью 50 на 50  [D]"
        : page == 1      ? "Цвет различает знаки ψ"
                         : "ρ молекулы минус сумма двух атомных плотностей  [D]");
    y += 35 + gap / 3;
    qValue(x, y, "Яркость", number(gain, 2) + "×");
    qBar(1, x, y + 22, w, (log2(gain) + 3) / 6);
    y += 50;
    if (section) {
        qValue(x, y, "Смещение среза", number(slice * h.a0, 2) + " Å");
        qBar(2, x, y + 21, w, .5 + slice / (.68 * lengthScale()), blue);
        y += 44;
    }
    button(
        {x, y - 5, 143, 31}, page == 1 ? "Протон" : "Протоны",
        [this] {
            showNuclei = !showNuclei;
            redrawQ();
        },
        showNuclei, "Условный размер ядер");
    button(
        {x + 151, y - 5, 143, 31}, "Вращение",
        [this] {
            rotating = !rotating;
            update();
        },
        rotating, "Автовращение  [V]");
    if (y + 56 < height())
        label(x, height() - 23, h.backend + "   /   Vulkan   /   " + renderer.name, 11, soft);
}
double cumulative() const {
    // Linear interpolation between tabulated samples, normalized on [0,40 a0].
    double partial = 0, total = 0;
    for (int i = 0; i < 800; i++) {
        double a = h.radial[i][orbital - 1], b = h.radial[i + 1][orbital - 1];
        double fraction = std::clamp(probeR / .05 - i, 0., 1.);
        partial += fraction * (a + (b - a) * fraction * .5);
        total += .5 * (a + b);
    }
    return partial / total;
}
QString qStatus() const {
    if (page == 3)
        return vPlaying ? "Волновой пакет" : packet ? "Пауза" : "Стационарное";
    if (twin)
        return playingBoth ? "Сравнение" : "Пауза";
    if (electronPacket())
        return electronPlaying ? "Волновой пакет" : "Пауза";
    if (page == 1)
        return "Стационарное";
    if (h.ended && h.r >= h.maxR)
        return "Разлёт";
    if (h.ended)
        return h.total() < 0 ? "Связаны" : "Завершено";
    if (h.moving)
        return h.total() < 0 ? "Захват" : "Движение";
    return h.launched ? "Пауза" : "Готово";
}
void qScene() {
    int w = view.width(), y = view.bottom() - 33;
    qOrigin = QPointF(view.center().x() + .5, view.center().y() + .5);
    double span = lengthScale();
    if (page == 2)
        span = std::max(span, (h.r / h.a0 + 5.8) * view.height() / (w * .91));
    qScale = view.height() * qZoom / span;
    if (qDirty || qImage.size() != view.size()) {
        float factor = std::min({aa, 4096. / w, 4096. / view.height()});
        const auto &g = h.grid[0];
        std::vector<Ball> params = {
            {page == 1 ? 0.f : float(h.r / (2 * h.a0)), float(h.gCoeff()), float(h.uCoeff()), float(gain),
             float(section), float(electronPacket() ? interference : showSigns),
             float(page == 2 ? 1 : std::array{1, 1, 2, 2, 4, 2}[orbital]), float(slice)},
            {float(g[8]), float(g[9]), float(g[10]), float(showNuclei), 6.f * factor,
             float(page == 2 && h.high), float(relativeCos(electronPhase)), 0}};
        Camera c{qRound(w * factor),
                 qRound(view.height() * factor),
                 0,
                 -1,
                 float(qScale * factor),
                 float(phi),
                 float(theta),
                 float(electronPacket() ? 7
                       : page == 1      ? orbital
                       : difference     ? 6
                                        : 5)};
        auto result =
            renderer.draw(c, params, page == 2 && h.high ? &h.accurate->field(h.r, h.triplet) : nullptr);
        qImage = result.size() == view.size()
                     ? result.copy()
                     : result.scaled(view.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        qDirty = false;
    }
    pen->drawImage(view.topLeft(), qImage);
    pen->save();
    pen->setClipRect(view);
    if (page == 1 && !electronPacket()) {
        double pr = (section ? sqrt(std::max(0., probeR * probeR - slice * slice)) : probeR) * qScale;
        pen->setBrush(Qt::NoBrush);
        pen->setPen(QPen(QColor(216, 240, 255, 110), 1., Qt::DashLine));
        pen->drawEllipse(qOrigin, pr, pr);
        double u = qOrigin.x() + pr;
        if (u < w - 100 && pr > 0) {
            dot(u, qOrigin.y(), 4, ink);
            box({int(u) + 9, int(qOrigin.y()) - 15, 86, 29}, QColor(6, 17, 29, 214), 6);
            label(u + 17, qOrigin.y(), number(probeR, 2) + " a₀", 12, ink, 600);
        }
    } else if (page == 2) {
        double a = h.r * qScale / (2 * h.a0) * cos(theta);
        QPointF d(a * cos(phi), -a * sin(phi));
        if (fabs(phi) < .28 && fabs(theta) < .28 && a > 8 && a < w * .47) {
            int guide = std::min(view.bottom() - 89, qRound(qOrigin.y() + 2.25 * qScale + std::abs(d.y())));
            int left = qRound(qOrigin.x() - d.x()), rightx = qRound(qOrigin.x() + d.x());
            QColor t("#8ea5bb");
            rule(left, guide, rightx, guide, t);
            rule(left, guide - 5, left, guide + 5, t);
            rule(rightx, guide - 5, rightx, guide + 5, t);
            txt({int(qOrigin.x()) - 80, guide + 5, 160, 24}, number(h.r, 3) + " Å", 13, ink, 600,
                Qt::AlignCenter);
        }
    }
    pen->restore();
    label(27, 97, page == 1 ? "Водород   /   " + orbitalName() : "Водород   /   H₂", 23, ink, 650);
    label(28, 128, page == 1 ? "1 электрон    ·    1 протон" : QString("2 электрона    ·    2 протона"), 14,
          muted);
    right(w - 25, 98, section ? "Плоское сечение" : "Проекция плотности", 13, muted);
    right(w - 25, 122,
          page == 1 ? "Аналитическое решение"
          : h.high  ? "FCI   /   таблица PySCF"
                    : "FCI   /   " + h.backend,
          12, highlight);
    if (page == 2) {
        button(
            {26, 152, 94, 29}, "STO-3G", [this] { setQuality(false); }, !h.high,
            "Расчёт при запуске в минимальном базисе  [B]", 12);
        button(
            {126, 152, 98, 29}, "cc-pVQZ", [this] { setQuality(true); }, h.high,
            "Энергия и плотность из предварительного расчёта FCI в большом базисе  [B]", 12);
    }
    double unit = page == 1 ? (qScale > 65 ? 1 : qScale > 25 ? 2 : 5) : 1;
    double size = unit * qScale / (page == 1 ? 1 : h.a0);
    while (size > 130) {
        unit *= .5;
        size *= .5;
    }
    rule(28, y, 28 + size, y, ink, 2);
    rule(28, y - 4, 28, y + 4, ink);
    rule(28 + size, y - 4, 28 + size, y + 4, ink);
    label(28, y - 19, QString::number(unit, 'g', 3) + (page == 1 ? " a₀" : " Å"), 12, muted);
    int x = w / 2 - 139;
    auto key = [&](QString t, QColor c, int advance) {
        dot(x, y, 5, c);
        label(x + 13, y, t, 13, muted);
        x += advance;
    };
    if (page == 1 && showSigns && !electronPacket()) {
        key("ψ > 0", QColor("#58dffc"), 87);
        if (orbital != 1)
            key("ψ < 0", coral, 87);
        if (showNuclei)
            key("Протон", gold, 85);
    } else if ((page == 2 && difference) || (electronPacket() && interference)) {
        key("Прирост", highlight, 118);
        key("Убыль", coral, 96);
    } else {
        key("Электроны", QColor("#58dffc"), 134);
        if (showNuclei)
            key(page == 1 ? "Протон" : "Протоны", gold, 112);
    }
    button({w - 189, y - 20, 41, 37}, "−", [this] { zoomQ(.85); }, false, "Отдалить", 21);
    button(
        {w - 142, y - 20, 66, 37}, number(qZoom * 100, 0) + "%", [this] { qHome(); }, false,
        "Сбросить камеру  [F]");
    button({w - 70, y - 20, 41, 37}, "+", [this] { zoomQ(1.16); }, false, "Приблизить", 20);
    if (section && view.contains(cursor) && cursor.y() > (page == 2 && cursor.x() < 228 ? 186 : 154) &&
        cursor.y() < y - 35) {
        double a = (cursor.x() - qOrigin.x()) / qScale, b = (qOrigin.y() - cursor.y()) / qScale;
        double along = cos(phi) * a + sin(phi) * b;
        double xx = along * cos(theta) + slice * sin(theta), yy = -sin(phi) * a + cos(phi) * b,
               zz = slice * cos(theta) - along * sin(theta);
        double rho = electronPacket() ? h.coherent(xx, yy, zz, relativeCos(electronPhase), interference)
                     : page == 1      ? h.atomDensity(orbital, xx, yy, zz)
                                      : h.density(xx, yy, zz, difference);
        int xx0 = std::clamp(cursor.x() + 12, 10, w - 209), yy0 = cursor.y() - 35;
        box({xx0, yy0, 196, 32}, panel, 6, line);
        label(xx0 + 12, yy0 + 16,
              QString(((page == 2 && difference) || (electronPacket() && interference)) ? "Δρ  " : "ρ  ") +
                  QString::number(rho, 'g', 5) + " e/Å³",
              13, ink);
    }
}
void qChart() {
    int w = view.width(), y = view.bottom() + 1;
    pen->fillRect(0, y, w, height() - y, bg);
    rule(0, y, w, y);
    if (electronPacket()) {
        electronicChart(w, y);
        return;
    }
    if (page == 1) {
        label(26, y + 31, "Распределение по радиусу", 16, ink, 600);
        right(w - 26, y + 31, "Максимум   " + number(peakRadius(), 3) + " a₀", 14, highlight, 600);
    } else {
        button(
            {22, y + 12, 124, 35},
            h.moving     ? "Пауза"
            : h.ended    ? "Повторить"
            : h.launched ? "Продолжить"
                         : "Сблизить",
            [this] {
                h.toggle();
                redrawQ();
            },
            false, "Эксперимент с 3,2 Å и скоростью 0,08 Å/фс  [Пробел]", 13, true);
        button(
            {153, y + 12, 40, 35}, "↺",
            [this] {
                h.place(3.2);
                redrawQ();
            },
            false, "Вернуть два атома  [R]", 20);
        for (int i = 0; i < 3; i++)
            button(
                {210 + 47 * i, y + 12, 43, 35}, QStringList{"½×", "1×", "2×"}[i],
                [this, i] {
                    qSpeed = i;
                    update();
                },
                qSpeed == i);
        right(w - 25, y + 29, number(h.time, 2) + " фс", 15, ink, 600);
        right(w - 151, y + 29, "E  " + number(h.total(), 3) + " эВ", 14, highlight, 600);
        if (w > 830)
            right(w - 314, y + 29, "U  " + number(h.potential(), 3) + " эВ", 14, ink, 550);
    }
    y += 58;
    rule(23, y, w - 23, y);
    const bool atom = page == 1;
    double x0 = atom ? 0 : h.minR, x1 = graphMax();
    double vmax =
        atom ? h.probability(orbital, peakRadius()) * 1.14 : std::max(7., ceil(h.potential() + .35));
    double vmin = atom ? 0. : -6.3;
    int y0 = y + 37, ph = height() - y0 - 32;
    qPlot = {63, y0, w - 95, ph};
    auto px = [&](double x) { return qPlot.left() + (qPlot.width() - 1) * (x - x0) / (x1 - x0); };
    auto py = [&](double v) { return qPlot.top() + (qPlot.height() - 1) * (vmax - v) / (vmax - vmin); };
    auto fn = [&](double x) { return atom ? h.probability(orbital, x) : h.interp(x, h.triplet ? 5 : 4); };
    label(26, y + 18, atom ? "P(r)   /   a₀⁻¹" : "Энергия взаимодействия   /   эВ", 13, muted, 550);
    if (!atom) {
        dot(w - 292, y + 18, 4, highlight);
        label(w - 281, y + 18, "Синглет", 12, h.triplet ? muted : ink);
        dot(w - 191, y + 18, 4, gold);
        label(w - 180, y + 18, "Триплет", 12, h.triplet ? ink : muted);
    }
    right(w - 26, y + 18, atom ? "r   /   a₀" : "R   /   Å", 12, muted, 600);
    for (int i = 0; i <= 4; i++) {
        double v = i * .25 * (vmax - vmin) + vmin;
        rule(qPlot.left(), py(v), qPlot.right(), py(v), line);
        if (i % 2 == 0)
            right(qPlot.left() - 10, py(v), number(v, atom ? 2 : 1), 11, muted);
    }
    for (int i = 0; i <= 6; i++) {
        double x = atom ? i * x1 / 6 : std::array{.25, 1., 2., 3., 4., 5., 5.25}[i];
        if (!atom && i == 6)
            continue;
        rule(px(x), qPlot.top(), px(x), qPlot.bottom(), QColor("#1a2737"));
        txt({int(px(x)) - 25, qPlot.bottom() + 3, 50, 24}, QString::number(x, 'g', 3), 11, muted, 500,
            Qt::AlignCenter);
    }
    pen->save();
    pen->setClipRect(qPlot.adjusted(-1, -1, 1, 1));
    if (!atom) {
        pen->setPen(QPen(QColor("#8c9daf"), 1, Qt::DashLine));
        pen->drawLine(QPointF(qPlot.left(), py(0)), QPointF(qPlot.right(), py(0)));
        QPainterPath secondary;
        for (auto &row : h.grid) {
            QPointF point(px(row[0]), py(h.value(int(&row - &h.grid[0]), h.triplet ? 4 : 5)));
            if (&row == &h.grid[0])
                secondary.moveTo(point);
            else
                secondary.lineTo(point);
        }
        pen->setPen(QPen(h.triplet ? highlight : gold, 1.2, Qt::DashLine));
        pen->setBrush(Qt::NoBrush);
        pen->drawPath(secondary);
    }
    auto color = atom || !h.triplet ? highlight : gold;
    double pos = atom ? probeR : h.r;
    QPainterPath curve, shade;
    shade.moveTo(px(x0), py(0));
    curve.moveTo(px(x0), py(fn(x0)));
    for (int i = 0; i <= 800; i++) {
        double x = x0 + (x1 - x0) * i / 800.;
        QPointF point(px(x), py(fn(x)));
        curve.lineTo(point);
        if ((atom && x <= pos) || (!atom && fn(x) < 0))
            shade.lineTo(point);
        else if (!atom)
            shade.lineTo(px(x), py(0));
    }
    shade.lineTo(px(atom ? pos : x1), py(0));
    shade.closeSubpath();
    QColor fill = color;
    fill.setAlpha(34);
    pen->fillPath(shade, fill);
    pen->setBrush(Qt::NoBrush);
    pen->setPen(QPen(color, 2.1));
    pen->drawPath(curve);
    if (!atom && !h.triplet) {
        double x = px(h.minimum), y = py(h.interp(h.minimum, 4));
        dot(x, y, 3, highlight);
        if (h.r > 1.75)
            label(x + 15, y - 12, number(h.minimum, 3) + " Å", 11, highlight);
    }
    pen->restore();
    int marker = qRound(px(pos)), v = qRound(py(fn(pos)));
    rule(marker, qPlot.top(), marker, qPlot.bottom(), QColor("#b8d7e9"));
    dot(marker, v, 6, ink);
    dot(marker, v, 4, color);
    if (qPlot.contains(cursor)) {
        double x = x0 + (x1 - x0) * (cursor.x() - qPlot.left()) / (qPlot.width() - 1.);
        int lx = std::clamp(cursor.x() + 9, qPlot.left(), qPlot.right() - 203);
        rule(cursor.x(), qPlot.top(), cursor.x(), qPlot.bottom(), soft);
        box({lx, qPlot.top() + 2, 196, 27}, panel, 5, line);
        label(lx + 9, qPlot.top() + 15,
              number(x, 3) + (atom ? " a₀    " : " Å    ") + number(fn(x), 4) + (atom ? " a₀⁻¹" : " эВ"),
              12, ink, 550);
    }
}
void zoomQ(double k) {
    qZoom = std::clamp(qZoom * k, .58, 3.);
    redrawQ();
}
void qTick() {
    if (page == 3) {
        if (vPlaying) {
            phase = std::fmod(phase + .055 / vib->curves[basis].period(isotope), 1.);
            update();
        }
        return;
    }
    if (twin) {
        if (playingBoth) {
            moment = std::min(maxMoment, moment + (2 << qSpeed));
            if (moment == maxMoment)
                playingBoth = false;
            redrawQ();
        }
        return;
    }
    if (electronPacket() && electronPlaying) {
        electronPhase = std::fmod(electronPhase + .007, 1.);
        redrawQ();
    }
    if (page == 2 && h.moving) {
        h.advance(100 << qSpeed);
        redrawQ();
    }
    if (rotating) {
        theta += .009;
        redrawQ();
    }
}
void qPaint() {
    if (page == 3) {
        vibDraw();
        title();
    } else if (twin) {
        drawTwin();
        title();
    } else {
        qScene();
        title();
        qControls();
        qChart();
    }
    if (!toast.isEmpty()) {
        box({22, 173, 340, 38}, panel, 8, line);
        label(34, 192, toast, 13, highlight);
    }
    if (!help)
        return;
    pen->fillRect(rect(), QColor(3, 8, 17, 185));
    int x = width() / 2 - 332, y = height() / 2 - 273;
    box({x, y, 664, 546}, panel, 14, line);
    buttons.clear();
    button(
        {x + 601, y + 20, 39, 34}, "×",
        [this] {
            help = false;
            update();
        },
        false, "", 21);
    x += 29;
    y += 36;
    label(x, y,
          page == 3   ? "Колебания и изотопы"
          : page == 1 ? "Водород и орбитали"
                      : "От двух атомов к молекуле",
          21, ink, 600);
    QStringList lines =
        page == 3 ? QStringList{"Рассчитываем движение ядер вдоль связи без вращения (J = 0).",
                                "Меняйте изотопы для сравнения на одном потенциале. Меняйте",
                                "базис для проверки чувствительности результата к форме орбиталей.",
                                "STO-3G рассчитан при запуске. Остальные потенциалы заранее",
                                "вычислены в PySCF. Все колебательные уровни считаются локально.",
                                "Линии — энергии. Формы над ними — плотности с разным масштабом.",
                                "Щёлкните по уровню. Внизу появится плотность вероятности P(R).",
                                "Пробел включает пакет из уровней 0 и 1 с равными амплитудами.",
                                "Сравнение в см⁻¹ дано для перехода 0 → 1, J = 0 (Niu и др., 2014).",
                                "Эффекты сверх приближения Борна — Оппенгеймера не учтены."}
        : twin    ? QStringList{"Обе пары стартуют с 3,2 Å на синглетной поверхности. B — базис.",
                                "Слева нет отвода энергии, справа действует локальное трение.",
                                "Пробел запускает или останавливает показ, R возвращает начало.",
                                "Переместите метку на графике, чтобы рассмотреть любой момент.",
                                "При удалении ядер на 5,25 Å расчёт останавливается на границе.",
                                "Меняйте скорость и трение γ. Даже с трением возможен разлёт.",
                                "Остановленная сторона сохраняет свой последний кадр и время.",
                                "Тусклая часть кривой — будущее в пределах 105 фс. Выбор параметра",
                                "запускает расчёт заново. Справа сила трения действует близко к яме.",
                                "Для выхода нажмите Esc или C."}
        : electronPacket() ? QStringList{"Пакет — суперпозиция с равными весами 1s и 2pₓ. Относительная",
                                         "фаза меняется из-за разности энергий, обе вероятности равны ½.",
                                         "Период равен h / ΔE. Одна аттосекунда (ас) равна 10⁻¹⁸ с.",
                                         "График показывает среднюю координату вдоль оси 2pₓ. Измерения",
                                         "отдельных электронов при этом могут дать разные координаты.",
                                         "D выделяет интерференционный член. Бирюзовый означает прирост",
                                         "относительно некогерентной смеси, оранжевый — убыль.",
                                         "При фазе π/2 этот член равен нулю, цвет на карте пропадает.",
                                         "Ползунок и график задают время. Пробел — пуск, R — к началу.",
                                         "Подготовка состояния и излучение в эту модель не входят."}
        : page == 1 ? QStringList{"Яркость кодирует электронную плотность. При включённом знаке",
                                  "голубой и оранжевый различают положительную и отрицательную ψ.",
                                  "В проекции цвета двух знаков могут смешиваться вдоль луча.",
                                  "Сечение показывает одну плоскость. Наведите мышь для замера ρ.",
                                  "Круг обозначает радиус сферы измерения. Двигайте ползунок или",
                                  "щелкните по нижнему графику, чтобы менять её размер.",
                                  "P(r) — плотность вероятности по радиусу. Площадь до метки даёт",
                                  "вероятность обнаружить электрон внутри сферы. 1 a₀ ≈ 0,529 Å.",
                                  "Помеченный протон увеличен. Орбитали рассчитаны аналитически",
                                  "для неподвижного ядра без релятивистских поправок."}
                    : QStringList{"Пробел запускает столкновение с расстояния 3,2 Å. Нажмите ещё",
                                  "раз для паузы. R возвращает начальное положение. T меняет отвод",
                                  "энергии. Без него при этой скорости атомы снова разлетаются.",
                                  "Перетащите маркер графика для статического исследования U(R).",
                                  "U отсчитана от двух отдельных атомов в том же базисе. E = U + K.",
                                  "Отвод — внешняя сила трения, без моделирования фотонов.",
                                  "B меняет базис. STO-3G рассчитан при запуске, cc-pVQZ — заранее.",
                                  "Ядра движутся классически вдоль оси. Для состояний ядер есть",
                                  "вкладка «Колебания». D показывает разность относительно",
                                  "двух атомов в том же базисе. Бирюзовый — прирост, рыжий — убыль."};
    if (page == 3)
        lines << " " << "I — изотоп, B — базис, ↑ и ↓ — уровень, R — начало периода."
              << "← и → сдвигают фазу пакета. Экспорт CSV сохраняет все 6 уровней."
              << vib->backend + "   /   Метод Нумерова   /   Шаг 0,01 Å";
    else
        lines << " "
              << (twin ? "Экспорт CSV сохраняет данные обоих опытов."
                       : "Мышь вращает вид. Колесо — масштаб, F — исходный вид.")
              << (twin ? "← и → перемещают время на 0,1 фс."
                       : "S — сечение, V — вращение. C — два опыта в H₂. F1 — помощь.")
              << h.backend + "   /   Vulkan   /   " + renderer.name;
    y += 45;
    for (auto &t : lines) {
        txt({x, y - 16, 612, 32}, t, 14, t.startsWith(h.backend) ? highlight : muted);
        y += 32;
    }
}
void qPress() {
    if (page == 3) {
        if (vBar.adjusted(-4, -3, 4, 3).contains(cursor)) {
            qDrag = 6;
            phaseAt(cursor.x());
        } else if (vGraph.contains(cursor)) {
            int best = 0;
            for (int i = 1; i < 6; i++)
                if (std::abs(rowY[i] - cursor.y()) < std::abs(rowY[best] - cursor.y()))
                    best = i;
            chooseLevel(best);
        }
        return;
    }
    if (twin) {
        if (twinGraph.adjusted(-5, -5, 5, 5).contains(cursor)) {
            qDrag = 5;
            twinScrub(cursor.x());
        }
        return;
    }
    if (qPlot.adjusted(-5, -5, 5, 5).contains(cursor)) {
        qDrag = 3;
        qSelect(3, cursor.x());
        return;
    }
    for (int i = 0; i < 3; i++)
        if (qSlider[i].contains(cursor)) {
            qDrag = i;
            qSelect(i, cursor.x());
            return;
        }
    if (view.contains(cursor)) {
        qDrag = 4;
        rotating = false;
    }
}
void quantumMouseMotion() {
    if (qDrag == 6) {
        phaseAt(cursor.x());
        return;
    }
    if (qDrag == 5) {
        twinScrub(cursor.x());
        return;
    }
    if (qDrag == 4) {
        phi += (last.y() - cursor.y()) * .008;
        theta += (cursor.x() - last.x()) * .008;
        last = cursor;
        redrawQ();
        return;
    }
    if (qDrag >= 0) {
        qSelect(qDrag, cursor.x());
        return;
    }
    QString hint;
    bool clickable = false;
    for (auto &b : buttons)
        if (b.rect.contains(cursor)) {
            clickable = true;
            hint = b.hint;
        }
    if (!help) {
        if (page == 3 && (vBar.contains(cursor) || vGraph.contains(cursor)))
            clickable = true;
        if (qPlot.contains(cursor) || (twin && twinGraph.contains(cursor)))
            clickable = true;
        for (auto &q : qSlider)
            if (q.contains(cursor))
                clickable = true;
    }
    setCursor(clickable                                              ? Qt::PointingHandCursor
              : page != 3 && !help && !twin && view.contains(cursor) ? Qt::OpenHandCursor
                                                                     : Qt::ArrowCursor);
    setToolTip(hint);
    update();
}
void qKey(int k) {
    if (page == 3) {
        vibKey(k);
        return;
    }
    if (twin) {
        if (k == Qt::Key_B)
            setQuality(!h.high);
        if (k == Qt::Key_Space)
            playTwin();
        if (k == Qt::Key_Left)
            shiftTwin(moment - 1);
        if (k == Qt::Key_Right)
            shiftTwin(moment + 1);
        if (k == Qt::Key_R)
            shiftTwin(0);
        if (k == Qt::Key_C)
            exitTwin();
        return;
    }
    if (page == 2 && k == Qt::Key_B)
        setQuality(!h.high);
    if (page == 2 && k == Qt::Key_C)
        openTwin();
    if (k == Qt::Key_Space && page == 2)
        h.toggle();
    if (k == Qt::Key_P && page == 1) {
        setOrbital(5);
        return;
    }
    if (electronPacket()) {
        if (k == Qt::Key_R) {
            selectPhase(0.);
            return;
        }
        if (k == Qt::Key_Space) {
            playElectron();
            return;
        }
        if (k == Qt::Key_D) {
            interference = !interference;
            redrawQ();
            return;
        }
        if (k == Qt::Key_Left || k == Qt::Key_Right) {
            selectPhase(std::fmod(electronPhase + 1. + (k == Qt::Key_Left ? -.01 : .01), 1.));
            return;
        }
    }
    if (k == Qt::Key_Space && page == 1)
        rotating = !rotating;
    if (k == Qt::Key_R && page == 2)
        h.place(3.2);
    if (k == Qt::Key_T && page == 2)
        h.bath = !h.bath;
    if (k == Qt::Key_D) {
        if (page == 1)
            showSigns = !showSigns;
        else
            difference = !difference;
    }
    if (k == Qt::Key_F)
        qHome();
    if (k == Qt::Key_S)
        section = !section;
    if (k == Qt::Key_V)
        rotating = !rotating;
    if (k == Qt::Key_Left || k == Qt::Key_Right) {
        int dir = k == Qt::Key_Left ? -1 : 1;
        if (page == 1)
            probeR = std::clamp(probeR + .1 * dir, 0., graphMax());
        else
            h.place(h.r + .01 * dir);
    }
    redrawQ();
}
bool quantumCSV(const QString &file) {
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly))
        return false;
    QTextStream t(&out);
    t.setRealNumberPrecision(15);
    if (page == 3) {
        if (!vibCSV(t))
            return false;
    } else if (twin) {
        t << "time_fs,bath,r_A,kinetic_eV,total_eV,removed_eV,basis,incident_A_fs,friction_fs^-1\n";
        for (int j = 0; j < 2; j++)
            for (auto &p : paths[j]) {
                t << p.t << ',' << j << ',' << p.r << ',' << p.kinetic << ',' << p.energy << ',' << p.heat
                  << ',' << (h.high ? "cc-pVQZ" : "STO-3G") << ',' << initialSpeed() << ','
                  << (j ? twinDamping() : 0.) << '\n';
                if (p.end)
                    break;
            }
    } else if (electronPacket()) {
        electronCSV(t);
    } else if (page == 1) {
        t << "radius_bohr,1s,2s,2px,3dxy\n";
        int i = 0;
        for (auto &row : h.radial) {
            t << .05 * i++;
            for (auto x : row)
                t << ',' << x;
            t << '\n';
        }
    } else if (h.high) {
        t << "distance_A,singlet_eV,triplet_eV,singlet_mid_e_bohr^-3,triplet_mid_e_bohr^-3\n";
        int i = 0;
        for (auto &row : h.accurate->values) {
            t << .25 + .01 * i++;
            for (auto x : row)
                t << ',' << x;
            t << '\n';
        }
    } else {
        t << "distance_A,singlet_Eh,triplet_Eh,reference_Eh,singlet_eV,triplet_eV,overlap,weight_u2\n";
        for (auto &row : h.grid) {
            for (int i = 0; i < 8; i++) {
                if (i)
                    t << ',';
                t << row[i];
            }
            t << '\n';
        }
    }
    t.flush();
    return out.commit();
}
int qDemo(QString path, QString mode) {
    if (mode == "--quantum-test")
        return qTest();
    if (mode == "--quantum-movie")
        return qMovie();
    ticker.stop();
    aa = 1;
    auto table = [&](QString name) {
        if (!path.isEmpty() && !quantumCSV(path + "/" + name + ".csv"))
            throw std::runtime_error("CSV export failed");
    };
    auto take = [&](QString name) {
        qDirty = true;
        auto image = grab().toImage();
        if (!path.isEmpty() && !image.save(path + "/" + name + ".png"))
            throw std::runtime_error("Screenshot failed");
    };
    setPage(1);
    setOrbital(1);
    take("atom");
    table("H");
    setOrbital(3);
    take("orbital");
    setOrbital(2);
    section = true;
    take("node");
    setOrbital(4);
    take("dxy");
    setOrbital(5);
    selectPhase(0.);
    take("wave");
    section = false;
    interference = true;
    take("interference");
    table("electron");
    interference = false;
    section = true;
    selectPhase(.5);
    take("wave-half");
    if (mode == "--quantum-atom")
        return 0;
    setOrbital(1);
    setPage(2);
    h.place(h.minimum);
    take("molecule");
    table("H2");
    difference = true;
    take("change");
    section = true;
    take("slice");
    section = false;
    difference = false;
    h.collide();
    h.advance(8300);
    h.moving = false;
    take("approach");
    openTwin();
    shiftTwin(448);
    take("dual");
    table("collision");
    shiftTwin(1050);
    take("end");
    exitTwin();
    setQuality(true);
    h.place(h.minimum);
    take("precise");
    table("H2-ccq");
    difference = true;
    take("redistribution");
    difference = false;
    openTwin();
    shiftTwin(448);
    take("accurate-twin");
    table("capture-ccq");
    tuneTwin(2, 1);
    shiftTwin(780);
    take("scattering");
    table("scattering-ccq");
    tuneTwin(0, 2);
    exitTwin();
    h.triplet = true;
    h.place(2.1);
    take("triplet");
    resize(1060, 730);
    section = true;
    take("small");
    help = true;
    take("help-q");
    help = false;
    resize(1400, 890);
    setPage(3);
    take("spectrum");
    packet = true;
    phase = .45;
    take("packet");
    table("vibration");
    chooseLevel(3);
    isotope = 2;
    take("deuterium");
    resize(1060, 730);
    take("small-spectra");
    help = true;
    take("help-spectra");
    fprintf(stderr, "H2: %.8f A, %.7f eV, %s on %s\n", h.minimum, h.interp(h.minimum, 4),
            qPrintable(h.backend), qPrintable(renderer.name));
    return 0;
}
int qTest() {
    ticker.stop();
    resize(1240, 800);
    auto tap = [&](int key) {
        QKeyEvent e(QEvent::KeyPress, key, Qt::NoModifier);
        QApplication::sendEvent(this, &e);
    };
    auto click = [&](QPoint pos) {
        grab();
        QMouseEvent down(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton,
                         Qt::NoModifier);
        QMouseEvent up(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(this, &down);
        QApplication::sendEvent(this, &up);
    };
    tap(Qt::Key_1);
    setOrbital(1);
    auto a = grab().toImage();
    if (page != 1 || qImage.isNull() || std::abs(cumulative() - .32332358) > .0004)
        return 31;
    click({width() - side + 200, 133});
    if (orbital != 3 || a == grab().toImage())
        return 32;
    tap(Qt::Key_S);
    grab();
    click(qSlider[2].center());
    if (!section || std::abs(slice) > .1)
        return 33;
    click(qPlot.center());
    if (std::abs(probeR - 8) > .03)
        return 34;
    tap(Qt::Key_P);
    qTick();
    grab();
    if (!electronPacket() || electronPhase <= 0 || std::abs(electronicPeriod() - 405.28796) > .0001)
        return 58;
    click(qPlot.center());
    if (electronPlaying || std::abs(electronPhase - .5) > .003 || meanX(electronPhase) > -.74)
        return 59;
    tap(Qt::Key_D);
    auto phaseA = grab().toImage();
    tap(Qt::Key_R);
    if (!interference || phaseA == grab().toImage())
        return 60;
    click({365, 30});
    if (page != 2 || section)
        return 35;
    tap(Qt::Key_Space);
    for (int i = 0; i < 55; i++)
        qTick();
    if (h.time < 21.99 || h.total() >= 0 || !h.moving)
        return 36;
    tap(Qt::Key_Space);
    if (h.moving)
        return 37;
    tap(Qt::Key_D);
    if (!difference)
        return 38;
    auto change = grab().toImage();
    tap(Qt::Key_D);
    if (grab().toImage() == change)
        return 39;
    tap(Qt::Key_C);
    grab();
    if (!twin || !playingBoth || twinGraph.isEmpty())
        return 40;
    click(twinGraph.center());
    if (playingBoth || std::abs(moment - maxMoment / 2) > 1 || paths[0][moment].r < 4. ||
        paths[1][moment].energy > 0)
        return 41;
    tap(Qt::Key_F1);
    if (!help)
        return 42;
    tap(Qt::Key_Escape);
    if (help || !twin)
        return 43;
    tap(Qt::Key_Escape);
    if (twin)
        return 44;
    tap(Qt::Key_3);
    grab();
    if (page != 0 || frame.isNull())
        return 45;
    tap(Qt::Key_2);
    tap(Qt::Key_T);
    if (h.bath)
        return 46;
    tap(Qt::Key_R);
    tap(Qt::Key_Space);
    for (int i = 0; i < 200; i++)
        qTick();
    if (!h.ended || h.r != h.maxR)
        return 47;
    resize(1060, 730);
    grab();
    tap(Qt::Key_B);
    grab();
    if (!h.high || std::abs(h.minimum - .74186) > .00003)
        return 54;
    tap(Qt::Key_C);
    grab();
    tuneTwin(2, 1);
    shiftTwin(1049);
    grab();
    if (maxMoment > 215 || maxMoment < 206 || paths[1][moment].r < 5.24 || paths[1][moment].energy < 0)
        return 55;
    tuneTwin(0, 2);
    shiftTwin(1049);
    if (paths[0][moment].energy < 0 || paths[1][moment].energy > -4.72)
        return 56;
    tap(Qt::Key_Escape);
    tap(Qt::Key_B);
    if (h.high)
        return 57;
    tap(Qt::Key_4);
    grab();
    if (page != 3 || !vib || std::abs(vib->curves[3].waveNumber(0) - 4163.21497) > .01)
        return 48;
    tap(Qt::Key_I);
    tap(Qt::Key_B);
    if (isotope != 1 || basis != 0)
        return 49;
    tap(Qt::Key_Space);
    qTick();
    if (!vPlaying || !packet || phase <= 0)
        return 50;
    click(vBar.center());
    if (vPlaying || std::abs(phase - .5) > .006)
        return 51;
    click({vGraph.center().x(), rowY[4]});
    if (packet || vNumber != 4)
        return 52;
    tap(Qt::Key_Down);
    if (vNumber != 3)
        return 53;
    fprintf(stderr, "Hydrogen UI passed: %s + Vulkan on %s\n", qPrintable(h.backend),
            qPrintable(renderer.name));
    return 0;
}
int qMovie() {
    ticker.stop();
    resize(1280, 800);
    aa = 1.14;
    setPage(1);
    setOrbital(1);
    for (int i = 0; i < 1200; i++) {
        if (i < 45)
            probeR = 1. + 1.1 * (1 - cos(i * .07));
        if (i == 45) {
            setOrbital(2);
            section = true;
        }
        if (i == 90) {
            section = false;
            setOrbital(3);
        }
        if (i >= 90 && i < 150)
            theta = .94 * sin((i - 90) * .052);
        if (i == 150)
            setOrbital(4);
        if (i >= 150 && i < 210) {
            phi = .24 + (i - 150) * .012;
            theta = .7 * sin((i - 150) * .056);
        }
        if (i == 210) {
            setOrbital(5);
            section = true;
        }
        if (i >= 210 && i < 405) {
            electronPhase = std::fmod((i - 210) / 112., 1.);
            interference = i >= 345;
        }
        if (i == 405) {
            setPage(2);
            setQuality(true);
            openTwin();
        }
        if (i > 405 && i <= 669) {
            moment = std::min(maxMoment, (i - 405) * 4);
            playingBoth = moment < maxMoment;
        }
        if (i == 702)
            tuneTwin(2, 1);
        if (i > 702 && i < 801) {
            moment = std::min(maxMoment, (i - 702) * 3);
            playingBoth = moment < maxMoment;
        }
        if (i == 801) {
            exitTwin();
            h.triplet = false;
            h.place(h.minimum);
            difference = false;
        }
        if (i == 861) {
            difference = true;
        }
        if (i >= 861 && i < 956) {
            section = i >= 910;
            phi = .26 * sin((i - 861) * .035);
        }
        if (i == 956) {
            setPage(3);
            basis = 0;
            isotope = 0;
            chooseLevel(0);
        }
        if (i == 996)
            basis = 3;
        if (i == 1036) {
            packet = vPlaying = true;
            phase = 0;
        }
        if (i == 1126) {
            isotope = 2;
            phase = 0;
        }
        if (i >= 1036)
            phase = std::fmod(phase + .1 / vib->curves[basis].period(isotope), 1.);
        qDirty = true;
        auto img = grab().toImage().convertToFormat(QImage::Format_RGBA8888);
        if (img.size() != QSize(1280, 800) ||
            fwrite(img.constBits(), 1, img.sizeInBytes(), stdout) != size_t(img.sizeInBytes()))
            return 1;
    }
    return 0;
}
