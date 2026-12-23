// Coherent, equal weight 1s + 2px state. The only time dependence is the
// relative phase. Neither an electron orbit nor a forced transition is used.
bool electronPlaying = false, interference = false;
double electronPhase = 0;
bool electronPacket() const {
    return page == 1 && orbital == 5;
}
double electronicGap() const {
    return -.75 * h.grid[0][14];
}
double electronicPeriod() const {
    return 1000 * Spectrum::hPlanck / electronicGap();
}
double relativeCos(double f) const {
    return std::cos(6.283185307179586 * f);
}
double meanX(double f) const {
    return 256. / (243. * std::sqrt(2.)) * relativeCos(f);
}
void selectPhase(double t) {
    electronPhase = std::clamp(t, 0., 1.);
    electronPlaying = false;
    redrawQ();
}
void playElectron() {
    electronPlaying = !electronPlaying;
    update();
}
void electronControls(int x, int &y, int r, int w, int gap) {
    qValue(x, y, "Амплитуды  1s  и  2pₓ", "1/√2   ·   1/√2");
    qValue(x, y + 28, "Разность энергий", number(electronicGap(), 4) + " эВ", highlight);
    qValue(x, y + 56, "Период", number(electronicPeriod(), 2) + " ас");
    y += 82 + gap;
    rule(x, y, r, y);
    y += 28;
    label(x, y, "Эволюция состояния", 15, ink, 650);
    qValue(x, y + 33, "Время в периоде", number(electronPhase * electronicPeriod(), 1) + " ас");
    qBar(0, x, y + 56, w, electronPhase);
    qValue(x, y + 84, "Относительная фаза", number(2 * electronPhase, 3) + " π");
    qValue(x, y + 111, "Среднее  ⟨x⟩", number(meanX(electronPhase), 4) + " a₀", highlight);
    button(
        {x, y + 134, 142, 31}, electronPlaying ? "Пауза" : "Пуск", [this] { playElectron(); }, false,
        "Пробел", 13, true);
    button(
        {x + 151, y + 134, w - 151, 31}, "В начало", [this] { selectPhase(0); }, false,
        "Нулевая фаза  [R]");
    y += 188 + gap;
}
void electronicChart(int w, int y) {
    label(26, y + 31, "Среднее положение электрона   /   ⟨x⟩, a₀", 16, ink, 600);
    right(w - 26, y + 31, number(electronPhase * electronicPeriod(), 1) + " ас", 15, highlight, 650);
    y += 58;
    rule(23, y, w - 23, y);
    label(26, y + 18, "Проекция на ось орбитали 2pₓ", 13, muted);
    right(w - 26, y + 18, "Время в периоде, ас", 13, muted);
    qPlot = {63, y + 37, w - 110, height() - y - 69};
    auto px = [&](double t) { return qPlot.left() + t * (qPlot.width() - 1); };
    auto py = [&](double a) { return qPlot.bottom() - (qPlot.height() - 1) * (.5 + a / 1.8); };
    for (double v : {-.75, 0., .75}) {
        rule(qPlot.left(), py(v), qPlot.right(), py(v), v ? line : soft);
        right(qPlot.left() - 13, py(v), number(v, 2), 12, muted);
    }
    for (int k = 0; k <= 4; k++) {
        double f = k * .25;
        rule(px(f), qPlot.top(), px(f), qPlot.bottom(), QColor("#253040"));
        txt({qRound(px(f)) - 30, qPlot.bottom() + 3, 60, 23}, number(f * electronicPeriod(), 1), 12, muted,
            500, Qt::AlignCenter);
    }
    QPainterPath path;
    for (int i = 0; i <= 400; i++) {
        double t = i / 400.;
        if (i == 0)
            path.moveTo(px(t), py(meanX(t)));
        else
            path.lineTo(px(t), py(meanX(t)));
    }
    pen->setPen(QPen(highlight, 2.4));
    pen->setBrush(Qt::NoBrush);
    pen->drawPath(path);
    int x = px(electronPhase), v = py(meanX(electronPhase));
    rule(x, qPlot.top(), x, qPlot.bottom(), ink);
    dot(x, v, 6, ink);
    dot(x, v, 4, highlight);
}
void electronCSV(QTextStream &t) {
    t << "time_as,phase_cycles,mean_x_bohr,cos_phase\n";
    for (int i = 0; i <= 400; i++) {
        double x = i / 400.;
        t << x * electronicPeriod() << ',' << x << ',' << meanX(x) << ',' << relativeCos(x) << '\n';
    }
}
