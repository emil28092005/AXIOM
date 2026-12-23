// Two copies of the same initial singlet state. Only the energy sink differs.
struct PairSample {
    double t, r, kinetic, energy, heat, cg, cu;
    bool end;
};
std::array<std::vector<PairSample>, 2> paths;
std::array<QImage, 2> pairsImg;
bool twin = false, playingBoth = false;
int moment = 0;
int maxMoment = 1050;
QRect twinGraph;
int speedChoice = 0, dampingChoice = 2;
double initialSpeed() const {
    return std::array{.08, .20, .35}[speedChoice];
}
double twinDamping() const {
    return std::array{.003, .01, .16}[dampingChoice];
}
void tuneTwin(int v, int g) {
    speedChoice = v;
    dampingChoice = g;
    for (auto &s : paths)
        s.clear();
    openTwin();
}
void preparePaths() {
    if (!paths[0].empty())
        return;
    std::array<Hydrogen, 2> sol = {h, h};
    for (int j = 0; j < 2; j++) {
        sol[j].triplet = false;
        sol[j].bath = j == 1;
        sol[j].incident = initialSpeed();
        sol[j].friction = twinDamping();
        sol[j].collide();
    }
    // Retain a shared time axis only until the last trajectory has ended.
    for (int frame = 0; frame <= 1050; frame++) {
        for (int j = 0; j < 2; j++) {
            auto &s = sol[j];
            paths[j].push_back(
                {s.time, s.r, s.kinetic(), s.total(), s.released, s.gCoeff(), s.uCoeff(), s.ended});
        }
        maxMoment = frame;
        if (sol[0].ended && sol[1].ended)
            break;
        for (auto &s : sol)
            s.advance(50);
    }
}
void openTwin() {
    h.moving = false;
    rotating = false;
    twin = true;
    moment = 0;
    playingBoth = true;
    preparePaths();
    redrawQ();
}
void exitTwin() {
    twin = playingBoth = false;
    redrawQ();
}
void playTwin() {
    if (moment == maxMoment)
        moment = 0;
    playingBoth = !playingBoth;
    redrawQ();
}
void shiftTwin(int pos) {
    moment = std::clamp(pos, 0, maxMoment);
    playingBoth = false;
    redrawQ();
}
void twinScrub(int x) {
    shiftTwin(qRound((x - twinGraph.left()) * double(maxMoment) / (twinGraph.width() - 1)));
}
void drawTwin() {
    int w = width(), m = w / 2, top = 62, bottom = height() - std::clamp(height() / 4, 195, 248);
    int head = top + 71, fieldHeight = bottom - head - 82;
    QColor colors[] = {gold, highlight};
    qPlot = {};
    for (auto &item : qSlider)
        item = {};
    pen->fillRect(0, top, w, height() - top, bg);
    label(24, top + 23, "Два столкновения", 18, ink, 650);
    label(24, top + 47, h.high ? "H + H   /   cc-pVQZ" : "H + H   /   STO-3G", 12, highlight, 550);
    int x0 = w > 1230 ? 298 : 235;
    label(x0, top + 30, "v, Å/фс", 13, muted);
    for (int i = 0; i < 3; i++)
        button(
            {x0 + 65 + i * 58, top + 14, 52, 33}, QStringList{"0,08", "0,20", "0,35"}[i],
            [this, i] { tuneTwin(i, dampingChoice); }, speedChoice == i,
            "Скорость сближения в обоих опытах", 12);
    x0 += w > 1230 ? 300 : 255;
    label(x0, top + 30, "γ, фс⁻¹", 13, muted);
    for (int i = 0; i < 3; i++)
        button(
            {x0 + 65 + i * 64, top + 14, 58, 33}, QStringList{"0,003", "0,01", "0,16"}[i],
            [this, i] { tuneTwin(speedChoice, i); }, dampingChoice == i,
            "Максимальная интенсивность трения в правом опыте", 12);
    button(
        {w - 194, top + 14, 166, 34}, "К молекуле  ×", [this] { exitTwin(); }, false,
        "Вернуться в эксперимент H₂  [Esc]");
    const auto &g = h.grid[0];
    for (int j = 0; j < 2; j++) {
        auto &p = paths[j][moment];
        int x = j * m, ww = j ? w - m : m;
        if (qDirty || pairsImg[j].size() != QSize(ww, fieldHeight)) {
            double factor = std::min({aa, 4096. / ww, 4096. / fieldHeight});
            int sw = qRound(ww * factor), sh = qRound(fieldHeight * factor);
            float scale = std::min(sw / 15.8f, sh / 9.4f);
            std::vector<Ball> params = {
                {float(p.r / (2 * h.a0)), float(p.cg), float(p.cu), 1, 0, 0, 1, 0},
                {float(g[8]), float(g[9]), float(g[10]), 1, 5.f * float(factor), float(h.high), 0, 0}};
            auto image = renderer.draw({sw, sh, 0, -1, scale, 0, 0, 5}, params,
                                       h.high ? &h.accurate->field(p.r, false) : nullptr);
            pairsImg[j] =
                image.size() == QSize(ww, fieldHeight)
                    ? image.copy()
                    : image.scaled(ww, fieldHeight, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
        pen->drawImage(x, head, pairsImg[j]);
        dot(x + 31, head + 32, 5, colors[j]);
        label(x + 47, head + 32, j ? "С отводом энергии" : "Без отвода энергии", 17, ink, 600);
        right(x + ww - 26, head + 32, number(p.r, 3) + " Å", 17, colors[j], 650);
        QString state = p.end          ? (p.energy < 0 ? "Связанная пара" : "Разлёт до 5,25 Å")
                        : p.energy < 0 ? "Связанная пара"
                        : (moment > 0 && p.r > paths[j][moment - 1].r) ? "Разлёт"
                                                                       : "Сближение";
        label(x + 28, bottom - 111, state, 14, colors[j], 600);
        if (p.end)
            right(x + ww - 26, bottom - 111, "Стоп при " + number(p.t, 2) + " фс", 13, muted);
        const double data[] = {p.kinetic, p.energy, p.heat};
        for (int i = 0; i < 3; i++) {
            int x0 = x + 28 + i * (ww - 25) / 3;
            label(x0, bottom - 57, QStringList{"Кинетическая", "Полная", "Отведено"}[i], 13, muted);
            label(x0, bottom - 31, number(data[i], 3) + " эВ", 17, i == 1 ? colors[j] : ink, 600);
        }
    }
    qDirty = false;
    rule(m, head, m, bottom, line);
    rule(0, bottom, w, bottom, line);
    int y = bottom + 15;
    button(
        {25, y, 114, 35},
        playingBoth           ? "Пауза"
        : moment == maxMoment ? "Повторить"
                              : "Пуск",
        [this] { playTwin(); }, false, "Пробел", 14, true);
    button({147, y, 45, 35}, "↺", [this] { shiftTwin(0); }, false, "Начало  [R]", 20);
    for (int i = 0; i < 3; i++)
        button(
            {209 + i * 48, y, 44, 35}, QStringList{"½×", "1×", "2×"}[i],
            [this, i] {
                qSpeed = i;
                update();
            },
            qSpeed == i);
    label(397, y + 17, "Расстояние H–H, Å", 14, muted, 550);
    right(w - 29, y + 17, number(moment * .1, 1) + " фс", 18, ink, 650);
    twinGraph = {62, y + 57, w - 102, height() - y - 91};
    auto px = [&](int i) { return twinGraph.left() + i * (twinGraph.width() - 1) / double(maxMoment); };
    auto py = [&](double x) { return twinGraph.bottom() - x * (twinGraph.height() - 1) / 5.5; };
    for (int i = 0; i <= 5; i++) {
        rule(twinGraph.left(), py(i), twinGraph.right(), py(i), line);
        if (i % 2 == 1)
            right(twinGraph.left() - 13, py(i), QString::number(i), 12, muted);
    }
    const int tick = maxMoment < 300 ? 2 : maxMoment < 570 ? 5 : 10;
    for (int n = 0; n * 10 <= maxMoment; n += tick) {
        int xx = px(n * 10);
        rule(xx, twinGraph.top(), xx, twinGraph.bottom(), QColor("#1d2836"));
        txt({xx - 28, twinGraph.bottom() + 3, 56, 23}, QString::number(n), 12, muted, 500, Qt::AlignCenter);
    }
    for (int j = 0; j < 2; j++) {
        QPainterPath curve;
        int stop = 0;
        for (int i = 0; i <= maxMoment; i++) {
            QPointF v(px(i), py(paths[j][i].r));
            if (i == 0)
                curve.moveTo(v);
            else
                curve.lineTo(v);
            stop = i;
            if (paths[j][i].end)
                break;
        }
        pen->setBrush(Qt::NoBrush);
        pen->setPen(QPen(colors[j].darker(245), 1.3));
        pen->drawPath(curve);
        pen->save();
        pen->setClipRect(QRectF(twinGraph.left() - 2, twinGraph.top() - 2,
                                px(moment) - twinGraph.left() + 3, twinGraph.height() + 5));
        pen->setPen(QPen(colors[j], 2.2));
        pen->drawPath(curve);
        pen->restore();
        dot(px(std::min(moment, stop)), py(paths[j][moment].r), 5, colors[j]);
    }
    rule(px(moment), twinGraph.top(), px(moment), twinGraph.bottom(), ink);
    if (twinGraph.contains(cursor)) {
        auto tx = std::clamp(cursor.x(), twinGraph.left(), twinGraph.right());
        rule(tx, twinGraph.top(), tx, twinGraph.bottom(), muted);
        int bx = std::clamp(tx + 6, twinGraph.left(), twinGraph.right() - 98);
        box({bx, twinGraph.top(), 95, 25}, panel, 5, line);
        label(bx + 9, twinGraph.top() + 12,
              number(.1 * maxMoment * (tx - twinGraph.left()) / (twinGraph.width() - 1), 1) + " фс", 12,
              ink);
    }
}
