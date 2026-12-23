// Page 3. The electronic basis can be varied while keeping the nuclear
// equation fixed, or the reduced mass varied on the same surface.
std::unique_ptr<Spectrum> vib;
int basis = 3, isotope = 0, vNumber = 0;
bool packet = false, vPlaying = false;
double phase = 0.;
QRect vBar, vGraph, vProbability;
int rowY[6] = {};
QString isotopeName(int n) const {
    return QStringList{"H₂", "HD", "D₂"}[n];
}
QString basisName(int n) const {
    return QStringList{"STO-3G", "cc-pVDZ", "cc-pVTZ", "cc-pVQZ"}[n];
}
void chooseLevel(int n) {
    vNumber = std::clamp(n, 0, 5);
    packet = vPlaying = false;
    phase = 0;
    update();
}
void cyclePacket() {
    if (!packet) {
        packet = vPlaying = true;
        phase = 0;
    } else
        vPlaying = !vPlaying;
    update();
}
void phaseAt(int x) {
    phase = std::clamp((x - vBar.left()) / (vBar.width() - 1.), 0., 1.);
    packet = true;
    vPlaying = false;
    update();
}
void vibKey(int key) {
    if (key == Qt::Key_Space)
        cyclePacket();
    if (key == Qt::Key_R) {
        phase = 0;
        vPlaying = false;
    }
    if (key == Qt::Key_Up || key == Qt::Key_Down)
        chooseLevel(vNumber + (key == Qt::Key_Up ? 1 : -1));
    if (key == Qt::Key_Left || key == Qt::Key_Right) {
        packet = true;
        vPlaying = false;
        phase = std::fmod(1. + phase + (key == Qt::Key_Right ? .01 : -.01), 1.);
    }
    if (key == Qt::Key_I) {
        isotope = (isotope + 1) % 3;
        phase = 0;
    }
    if (key == Qt::Key_B) {
        basis = (basis + 1) % 4;
        phase = 0;
    }
    update();
}
void vibControls() {
    int x = width() - side + 22, r = width() - 23, w = r - x;
    pen->fillRect(x - 22, 62, side, height() - 62, panel);
    rule(x - 22, 62, x - 22, height());
    int y = 95, gap = std::clamp((height() - 730) / 4, 0, 37);
    const auto &c = vib->curves[basis];
    const double measurement = Spectrum::experiment[isotope];
    label(x, y, "Изотопный состав", 16, ink, 650);
    for (int j = 0; j < 3; j++) {
        button(
            {x + j * 100, y + 23, 94, 34}, isotopeName(j),
            [this, j] {
                isotope = j;
                phase = 0;
                update();
            },
            isotope == j, QStringList{"Два протона", "Протон и дейтрон", "Два дейтрона"}[j], 15);
    }
    y += 77 + gap;
    rule(x, y, r, y);
    y += 28;
    label(x, y, "Электронный базис", 16, ink, 650);
    right(r, y, "FCI", 13, highlight, 600);
    y += 34;
    label(x + 10, y, "Базис", 12, muted);
    right(x + 180, y, "Rₑ, Å", 12, muted);
    right(r - 9, y, "0 → 1, см⁻¹", 12, muted);
    y += 28;
    for (int b = 0; b < 4; b++) {
        auto &surface = vib->curves[b];
        bool act = b == basis;
        button(
            {x, y - 16, w, 33}, "",
            [this, b] {
                basis = b;
                phase = 0;
                update();
            },
            act,
            b == 0 ? "Две базисные функции, расчёт при запуске"
                   : "Предварительный расчёт PySCF, " + QString::number(std::array{2, 10, 28, 60}[b]) +
                         " функций");
        QColor color = act ? highlight : ink;
        label(x + 10, y, basisName(b), 13, color, 600);
        right(x + 180, y, number(surface.re, 5), 13, color);
        right(r - 9, y, number(surface.waveNumber(isotope), 2), 13, color, 650);
        y += 38;
    }
    y += 4;
    qValue(x, y, "Эксперимент", number(measurement, 2) + " см⁻¹", gold);
    double delta = 100. * (c.waveNumber(isotope) / measurement - 1.);
    qValue(x, y + 28, "Отклонение", QString(delta > 0 ? "+" : "") + number(delta, 3) + " %",
           std::abs(delta) < .2 ? highlight : gold);
    y += 54 + gap;
    rule(x, y, r, y);
    y += 27;
    label(x, y, "Переход  v = 0 → 1", 16, ink, 650);
    qValue(x, y + 32, "Энергия", number(c.delta(isotope), 5) + " эВ");
    qValue(x, y + 59, "Период", number(c.period(isotope), 3) + " фс", highlight);
    qValue(x, y + 86, "Глубина ямы  Dₑ", number(c.depth, 4) + " эВ");
    y += 111 + gap;
    rule(x, y, r, y);
    y += 26;
    label(x, y, "Колебательный уровень", 15, ink, 650);
    for (int v = 0; v < 6; v++)
        button(
            {x + v * 50, y + 21, 44, 32}, QString::number(v), [this, v] { chooseLevel(v); },
            !packet && vNumber == v, "Выбрать v = " + QString::number(v), 14);
    if (y + 87 < height())
        label(x, height() - 24, vib->backend + "   /   J = 0    ·    Измерения Niu и др., 2014", 11, soft);
}
void vibDraw() {
    int w = width() - side, H = height(), bottom = H - 76;
    qPlot = {};
    for (auto &sl : qSlider)
        sl = {};
    const auto &c = vib->curves[basis];
    const auto &states = c.eigen[isotope];
    const auto rho = Spectrum::density(states, vNumber, packet, phase);
    double average = 0.;
    for (int i = 0; i < Spectrum::n; i++)
        average += Spectrum::dx * (.25 + i * Spectrum::dx) * rho[i];
    pen->fillRect(0, 62, w, H - 62, bg);
    label(26, 99, "Колебания ядер   /   " + isotopeName(isotope), 22, ink, 650);
    label(26, 130, "Потенциальная энергия и уровни, эВ", 14, muted);
    right(w - 27, 99, basisName(basis) + "    /    J = 0", 14, highlight, 600);
    right(w - 27, 130, "Минимум   " + number(c.re, 5) + " Å", 13, muted);
    int lower = std::clamp((H - 62) / 4, 162, 222);
    vGraph = QRect(74, 161, w - 112, bottom - lower - 232);
    vProbability = QRect(74, bottom - lower + 24, w - 112, lower - 56);
    double low = -c.depth - .15, high = states[5].energy + .49;
    auto px = [&](double x) { return vGraph.left() + (vGraph.width() - 1) * (x - .30) / 1.60; };
    auto py = [&](double value) {
        return vGraph.bottom() - (vGraph.height() - 1) * (value - low) / (high - low);
    };
    for (int j = 0; j <= 8; j++) {
        double x = .3 + j * .2;
        rule(px(x), vGraph.top(), px(x), vGraph.bottom(), QColor("#1d2938"));
        rule(px(x), vProbability.top(), px(x), vProbability.bottom(), QColor("#1d2938"));
        txt({qRound(px(x)) - 21, vProbability.bottom() + 3, 42, 25}, number(x, 1), 12, muted, 500,
            Qt::AlignCenter);
    }
    for (int j = -11; j < 0; j++) {
        double value = .5 * j;
        if (value < low || value > high)
            continue;
        rule(vGraph.left(), py(value), vGraph.right(), py(value), QColor("#1d2938"));
        right(vGraph.left() - 13, py(value), number(value, 1), 12, muted);
    }
    pen->save();
    pen->setClipRect(vGraph.adjusted(0, 0, 1, 2));
    QPainterPath potential;
    for (int i = 5; i <= 165; i++) {
        QPointF p(px(.25 + i * .01), py(c.potential[i]));
        if (i == 5)
            potential.moveTo(p);
        else
            potential.lineTo(p);
    }
    pen->setBrush(Qt::NoBrush);
    pen->setPen(QPen(ink, 2.2));
    pen->drawPath(potential);
    pen->setPen(QPen(QColor("#688096"), 1, Qt::DashLine));
    pen->drawLine(QPointF(px(c.re), vGraph.top()), QPointF(px(c.re), vGraph.bottom()));
    for (int j = 0; j < 6; j++) {
        auto &entry = states[j];
        bool active = packet ? j < 2 : j == vNumber;
        auto color = active ? highlight : QColor("#7192c5");
        double yy = py(entry.energy);
        rowY[j] = qRound(yy);
        double mx = 0;
        for (auto val : entry.u)
            mx = std::max(mx, val * val);
        QPainterPath curve;
        curve.moveTo(vGraph.left(), yy);
        double dy = std::min(
            58., .78 * std::abs(py(entry.energy) - py(j ? states[j - 1].energy : states[1].energy)));
        for (int i = 5; i <= 165; i++) {
            auto val = entry.u[i];
            curve.lineTo(px(.25 + i * .01), yy - val * val / mx * dy);
        }
        QColor fill = color;
        fill.setAlpha(active ? 98 : 42);
        pen->fillPath(curve, fill);
        pen->setBrush(Qt::NoBrush);
        pen->setPen(QPen(color, active ? 2. : 1.25));
        pen->drawPath(curve);
        rule(vGraph.left(), yy, vGraph.right() - 5, yy, color, active ? 1.25 : .7);
        auto cap = vGraph.right();
        box({cap - 156, rowY[j] - 12, 156, 24}, bg, 4);
        label(cap - 149, rowY[j], "v = " + QString::number(j), 13, color, 600);
        right(cap - 5, rowY[j], number(entry.energy, 4) + " эВ", 13, active ? ink : muted, 600);
    }
    pen->restore();
    rule(0, vGraph.bottom() + 20, w, vGraph.bottom() + 20, line);
    int top = vProbability.top() - 33;
    label(25, top,
          packet ? "Пакет  v = 0 + 1   /   P(R), Å⁻¹"
                 : "Уровень  v = " + QString::number(vNumber) + "   /   P(R), Å⁻¹",
          16, ink, 600);
    right(w - 27, top, "Среднее расстояние    " + number(average, 4) + " Å", 15, highlight, 600);
    auto base = vProbability.bottom();
    double peak = *std::max_element(rho.begin(), rho.end());
    double maxRho = packet ? 10. : std::ceil(peak * 1.05);
    auto xp = [&](double x) { return base - x * (vProbability.height() - 1) / maxRho; };
    for (int i = 0; i <= 2; i++) {
        double t = maxRho * i / 2.;
        right(vGraph.left() - 13, xp(t), number(t, 1), 12, muted);
        rule(vGraph.left(), xp(t), vGraph.right(), xp(t), line);
    }
    QPainterPath p;
    p.moveTo(px(.30), base);
    for (int i = 5; i <= 165; i++)
        p.lineTo(px(.25 + .01 * i), xp(rho[i]));
    QColor shade = highlight;
    shade.setAlpha(47);
    pen->fillPath(p, shade);
    pen->setPen(QPen(highlight, 2.1));
    pen->setBrush(Qt::NoBrush);
    pen->drawPath(p);
    rule(px(average), vProbability.top(), px(average), base, gold, 1.45);
    dot(px(average), base, 3, gold);
    label(vGraph.right() - 1, base + 16, "     Å", 12, muted);
    if (vProbability.contains(cursor)) {
        int i =
            std::clamp(qRound(5. + 160. * (cursor.x() - vGraph.left()) / (vGraph.width() - 1.)), 5, 165);
        int x = px(.25 + .01 * i), bx = std::clamp(x + 8, 74, vGraph.right() - 172);
        rule(x, vProbability.top(), x, base, soft);
        box({bx, vProbability.top(), 172, 27}, panel, 5, line);
        label(bx + 9, vProbability.top() + 13,
              number(.25 + .01 * i, 2) + " Å     " + number(rho[i], 3) + " Å⁻¹", 12, ink, 550);
    }
    rule(0, bottom, w, bottom, line);
    int y = bottom + 20;
    button(
        {24, y, 150, 36},
        !packet    ? "Пакет 0 + 1"
        : vPlaying ? "Пауза"
                   : "Пуск",
        [this] { cyclePacket(); }, false, "Когерентная смесь двух уровней  [Пробел]", 14, true);
    button(
        {182, y, 44, 36}, "↺",
        [this] {
            phase = 0;
            vPlaying = false;
            update();
        },
        false, "В начало периода  [R]", 20);
    vBar = {249, y + 5, w - 460, 27};
    int x = qRound(vBar.left() + phase * (vBar.width() - 1));
    rule(vBar.left(), y + 18, vBar.right(), y + 18, line, 4);
    rule(vBar.left(), y + 18, x, y + 18, highlight, 4);
    dot(x, y + 18, 6, highlight);
    right(w - 25, y + 18,
          number(phase * c.period(isotope), 2) + "  /  " + number(c.period(isotope), 2) + " фс", 15, ink,
          550);
    vibControls();
}
bool vibCSV(QTextStream &t) {
    t << "basis,species,R_A,U_eV";
    for (int j = 0; j < 6; j++)
        t << ",E" << j << "_eV,u" << j << "_A^-0.5";
    t << ",P_A^-1,packet,level,phase_cycles\n";
    const auto &c = vib->curves[basis];
    auto &series = c.eigen[isotope];
    auto rho = Spectrum::density(series, vNumber, packet, phase);
    for (int i = 0; i < Spectrum::n; i++) {
        t << basisName(basis) << ',' << QStringList{"H2", "HD", "D2"}[isotope] << ',' << .25 + .01 * i
          << ',' << c.potential[i];
        for (auto &level : series)
            t << ',' << level.energy << ',' << level.u[i];
        t << ',' << rho[i] << ',' << int(packet) << ',' << (packet ? -1 : vNumber) << ',' << phase << '\n';
    }
    return t.status() == QTextStream::Ok;
}
