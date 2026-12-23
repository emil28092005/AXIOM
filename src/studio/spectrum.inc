QRect stPeaks;
std::vector<int> stPeakX;
QString stFrequency(double value, int digits = 1) {
    return number(std::abs(value), digits) + (value < 0 ? "i" : "");
}
void stSpectrum() {
    auto &w = *studio;
    int y = view.bottom() + 1, r = view.width() - 24;
    pen->fillRect(0, y, view.width(), height() - y, bg);
    rule(0, y, view.width(), y);
    stPeaks = {};
    stTimeline = {};
    stPeakX.clear();
    if (!w.spectrumReady()) {
        if (w.motion == chem::Workshop::Relaxing) {
            stEnergies(y + 42, r);
            return;
        }
        label(25, y + 37, "Нормальные колебания", 16, ink, 650);
        if (w.motion == chem::Workshop::Analyzing) {
            int all = 3 * w.count(), done = w.harmonic.column;
            label(25, y + 82, QString("Матрица силовых постоянных   ·   %1 из %2").arg(done).arg(all), 15,
                  highlight);
            rule(26, y + 120, r, y + 120, line, 5);
            rule(26, y + 120, 26 + (r - 26) * done / all, y + 120, highlight, 5);
        } else {
            label(25, y + 82, "Выбери молекулу или собери её на вкладке «Сборка».", 14, muted);
            label(25, y + 111, "Расчёт ищет минимум энергии, затем находит частоты и направления смещений.",
                  14, muted);
            label(25, y + 147, "Нажми на линию в готовом спектре, чтобы увидеть движение ядер.", 14,
                  highlight);
        }
        return;
    }
    const auto &modes = w.harmonic.modes;
    const auto &mode = modes[w.chosen];
    bool heavy = !w.lightModes.empty();
    int water = chem::waterKind(w.atoms);
    label(24, y + 25, "ИК-спектр", 16, ink, 650);
    label(130, y + 25, "Относительная интенсивность", 12, muted);
    int x = std::min(393, r - 290);
    dot(x, y + 25, 4, highlight);
    label(x + 11, y + 25, chem::formula(w.atoms), 12, highlight, 600);
    if (heavy) {
        dot(x + 94, y + 25, 4, blue);
        label(x + 105, y + 25, water == 1 ? "H₂O" : "Лёгкие", 12, blue, 600);
    }
    if (water >= 0) {
        dot(x + 190, y + 25, 4, gold);
        label(x + 202, y + 25, "NIST", 12, gold, 600);
    }
    if (r > 862)
        right(r, y + 25, "Выбери линию мышью", 12, muted);
    stPeaks = {58, y + 57, r - 73, height() - y - 95};
    auto p = stPeaks;
    double maxWave = 1000, top = 1e-9;
    for (auto &m : modes) {
        maxWave = std::max(maxWave, std::abs(m.frequency));
    }
    for (auto &m : w.lightModes) {
        maxWave = std::max(maxWave, std::abs(m.frequency));
    }
    if (water >= 0)
        maxWave = std::max(maxWave, 3800.);
    maxWave = 500 * ceil(1.04 * maxWave / 500);
    auto px = [&](double f) { return p.left() + qRound(std::abs(f) / maxWave * (p.width() - 1)); };
    for (int j = 0; j <= 4; ++j) {
        int yy = p.bottom() - qRound((p.height() - 1) * j / 4.);
        rule(p.left(), yy, p.right(), yy, line);
        if (!(j % 2))
            right(p.left() - 10, yy, number(j * .25, 1), 11, muted);
    }
    for (int j = 0; j <= 8; ++j) {
        double f = j * maxWave / 8;
        int xx = px(f);
        rule(xx, p.top(), xx, p.bottom(), line);
        if (j != 8)
            txt({xx - 30, p.bottom() + 7, 60, 24}, number(f, 0), 11, muted, 500, Qt::AlignCenter);
    }
    right(r, p.bottom() + 18, "см⁻¹", 12, muted);
    if (water >= 0)
        for (int i = 0; i < 3; i++) {
            int xx = px(chem::waterReference(water, i));
            pen->setPen(QPen(gold, 1., Qt::DashLine));
            pen->drawLine(xx, p.top(), xx, p.bottom());
        }
    // Sum broadened positive-frequency lines before applying a shared
    // normalization to both isotope curves. A saddle is not an IR peak.
    auto profile = [&](const std::vector<chem::Mode> &list) {
        std::vector<double> values(p.width(), 0.);
        for (auto &m : list)
            if (m.frequency > 0) {
                int first = std::max(0, int((m.frequency - 88.) * (p.width() - 1.) / maxWave));
                int last = std::min(p.width() - 1, int((m.frequency + 88.) * (p.width() - 1.) / maxWave));
                for (int i = first; i <= last; ++i) {
                    double u = (m.frequency - i * maxWave / (p.width() - 1.)) / 22.;
                    values[i] += m.intensity * std::exp(-.5 * u * u);
                    top = std::max(top, values[i]);
                }
            }
        return values;
    };
    auto values = profile(modes);
    auto light = profile(w.lightModes);
    auto spectrumLine = [&](const auto &list, const auto &data, QColor c, bool current) {
        QPainterPath path;
        for (int i = 0; i < p.width(); ++i) {
            double yy = p.bottom() - data[i] / top * (p.height() - 5);
            if (!i)
                path.moveTo(p.x(), yy);
            else
                path.lineTo(p.x() + i, yy);
        }
        pen->setBrush(Qt::NoBrush);
        pen->setPen(QPen(c, current ? 2. : 1.35));
        pen->drawPath(path);
        path.lineTo(p.right(), p.bottom());
        path.lineTo(p.x(), p.bottom());
        path.closeSubpath();
        c.setAlpha(38);
        pen->fillPath(path, c);
        for (auto &m : list) {
            int xx = px(m.frequency);
            if (current)
                stPeakX.push_back(xx);
            if (m.frequency < 0)
                dot(xx, p.bottom() - 5, 4, coral);
            else if (current)
                rule(xx, p.bottom(), xx, p.bottom() - 7, highlight, 2);
        }
    };
    if (heavy)
        spectrumLine(w.lightModes, light, blue, false);
    spectrumLine(modes, values, highlight, true);
    int here = px(mode.frequency);
    rule(here, p.top(), here, p.bottom(), ink, 1);
    dot(here,
        p.bottom() - (mode.frequency < 0 ? 5 : qRound((p.height() - 5) * values[here - p.left()] / top)), 4,
        mode.frequency < 0 ? coral : ink);
    int pos = std::clamp(here, p.left() + 47, p.right() - 47);
    box({pos - 41, p.top() + 3, 82, 24}, panel, 6, line);
    txt({pos - 41, p.top() + 3, 82, 24}, stFrequency(mode.frequency), 12, ink, 600, Qt::AlignCenter);
}
void stModeControls() {
    auto &w = *studio;
    int x = width() - side + 21, r = width() - 21, y = 144;
    for (int i = 0; i < 2; i++) {
        stButton(
            {x + i * 152, y, 146, 33}, QString("GFN%1-xTB").arg(i + 1), [&w, i] { w.switchModel(i + 1); },
            w.model == i + 1);
    }
    y += 51;
    if (!w.spectrumReady()) {
        stButton(
            {x, y, 298, 38}, w.busy() ? "Остановить" : "Минимум + спектр", [&w] { w.vibrate(); }, false,
            "Оптимизация и расчёт внутренних мод", 14, true);
        y += 68;
        label(x, y, "Сила на свободном ядре", 13, muted);
        y += 28;
        label(x, y, number(w.surface.maxForce(w.atoms), 5) + " эВ/Å", 17, highlight, 650);
        y += 42;
        label(x, y, "Для спектра нужны свободные ядра.", 13, muted);
        y += 23;
        label(x, y, "Оптимизация меняет координаты.", 13, muted);
        y += 23;
        label(x, y, "Вернуть их можно через Ctrl+Z.", 13, muted);
        y += 35;
        if (std::any_of(w.atoms.begin(), w.atoms.end(), [](auto &a) { return a.fixed; })) {
            stButton({x, y, 298, 33}, "Открепить все", [&w] {
                chem::Geometry g = w;
                for (auto &a : g.atoms)
                    a.fixed = false;
                w.apply(g);
            });
            y += 48;
        }
    } else {
        auto &list = w.harmonic.modes;
        auto &m = list.at(w.chosen);
        int kind = chem::waterKind(w.atoms), which = chem::waterMode(w.atoms, m);
        auto choose = [&w](int delta) {
            int count = w.harmonic.modes.size();
            w.choose((w.chosen + count + delta) % count);
        };
        stButton({x, y, 34, 32}, "‹", [choose] { choose(-1); }, false, "Предыдущая мода", 19);
        stButton({r - 34, y, 34, 32}, "›", [choose] { choose(1); }, false, "Следующая мода", 19);
        stButton({x + 41, y, 216, 32}, QString("Мода   %1  /  %2   ▾").arg(w.chosen + 1).arg(list.size()),
                 [this, &w] {
                     QStringList names;
                     int j = 1;
                     for (auto &m : w.harmonic.modes)
                         names << QString("%1    %2 см⁻¹").arg(j++).arg(stFrequency(m.frequency));
                     stMenu(cursor, names, [&w](int i) { w.choose(i); });
                 });
        y += 59;
        label(x, y, stFrequency(m.frequency, 2) + " см⁻¹", 22, m.frequency < 0 ? coral : highlight, 650);
        if (m.frequency > 0)
            right(r, y, number(m.period(), 2) + " фс", 14, muted, 600);
        y += 29;
        QString desc = m.frequency < 0 ? "Мнимая частота  ·  неустойчивость"
                       : which < 0     ? "Гармоническое приближение"
                                       : QStringList{"Изгиб", "Симметричное растяжение",
                                                     "Асимметричное растяжение"}[which];
        label(x, y, desc, 14, ink, 600);
        y += 30;
        if (kind >= 0 && which >= 0) {
            double ref = chem::waterReference(kind, which);
            label(x, y, "NIST   ·   газ", 13, muted);
            right(r, y, number(ref, 2) + " см⁻¹", 14, gold, 600);
            y += 25;
            label(x, y, "Отклонение", 13, muted);
            right(r, y, number(100 * (m.frequency / ref - 1), 2) + " %", 13, ink, 600);
        } else {
            label(x, y, "Число внутренних мод", 13, muted);
            right(r, y, QString::number(list.size()), 14, ink, 600);
            y += 25;
            label(x, y, "Смещение для расчёта", 13, muted);
            right(r, y, number(w.harmonic.spacing, 3) + " Å", 13, ink, 600);
        }
        y += 26;
        rule(x, y, r, y);
        y += 16;
        if (m.frequency < 0)
            label(x, y + 16, "Выход из седла", 14, coral, 600);
        else
            stButton(
                {x, y, 146, 33}, w.oscillate ? "Пауза" : "Анимация", [&w] { w.oscillate = !w.oscillate; },
                w.oscillate);
        stButton({r - 146, y, 146, 33}, "Стрелки", [&w] { w.arrows = !w.arrows; }, w.arrows);
        y += 44;
        if (m.frequency < 0) {
            stButton(
                {x, y, 146, 33}, "По стрелкам", [&w] { w.escapeSaddle(1); }, false,
                "Сместить на 0,14 Å, оптимизировать и проверить спектр", 13, true);
            stButton(
                {r - 146, y, 146, 33}, "Против стрелок", [&w] { w.escapeSaddle(-1); }, false,
                "Исследовать другую сторону", 13);
        } else
            stButton(
                {x, y, 298, 33}, "Возбудить   ·   0,05 эВ", [&w] { w.excite(); }, false,
                "Передать энергию ядрам и включить динамику", 13, true);
        y += 55;
    }
    rule(x, y, r, y);
    y += 25;
    label(x, y, "Изотопы", 15, ink, 650);
    if (w.active())
        right(r, y, w.tag(w.selected), 13, highlight, 600);
    y += 22;
    bool hydrogen = std::any_of(w.atoms.begin(), w.atoms.end(), [](auto &a) { return a.type == 0; });
    stButton({x, y, 146, 33}, hydrogen ? "Все H → D" : "Все D → H", [&w] { w.changeIsotope(true); });
    stButton(
        {r - 146, y, 146, 33}, "Выбранный", [&w] { w.changeIsotope(false); }, false,
        "H ↔ D, ¹²C ↔ ¹³C, ¹⁴N ↔ ¹⁵N, ¹⁶O ↔ ¹⁸O");
    y += 56;
    label(x, y, "Щёлкни по атому для замены.", 12, muted);
    if (w.spectrumReady()) {
        int count = std::count_if(w.harmonic.modes.begin(), w.harmonic.modes.end(),
                                  [](auto &m) { return m.frequency < 0; });
        label(x, y + 26, QString("Мнимых частот   %1").arg(count), 13, count ? coral : highlight, 600);
        if (height() > 784 && w.active())
            label(x, y + 53, "Масса   " + number(w.atoms[w.selected].mass(), 6) + " а. е. м.", 12, muted);
    } else if (height() > 790 && w.active())
        label(x, y + 25, "Масса   " + number(w.atoms[w.selected].mass(), 6) + " а. е. м.", 12, muted);
}
