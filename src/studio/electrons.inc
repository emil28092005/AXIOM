QRect stIso, stCut, stFciButton;
void stBar(QRect &bar, int x, int r, int y, double fraction, QColor c) {
    bar = QRect(x, y - 9, r - x, 19);
    int pos = x + qRound((r - x) * std::clamp(fraction, 0., 1.));
    rule(x, y, r, y, line, 4);
    rule(x, y, pos, y, c, 4);
    dot(pos, y, 7, c);
    dot(pos, y, 3, panel);
}
void stAdjust(int id, int pos) {
    auto &w = *studio;
    auto r = id == 5 ? stIso : stCut;
    double f = std::clamp((pos - r.x()) / double(r.width()), 0., 1.);
    if (id == 5)
        w.iso() = w.moView ? .012 * pow(20., f) : .002 * pow(55., f);
    if (id == 6)
        w.cut = (f - .5) * w.lens.span;
    stRefresh();
}
void stChooseTab(int n) {
    auto &w = *studio;
    w.tab = n;
    w.tool = chem::Workshop::Move;
    w.measure.clear();
    w.stop();
    if (n != 0) {
        w.labels = false;
        w.forces = false;
    }
    stRefresh();
}
void stSwitch() {
    auto &w = *studio;
    int x = width() - side + 21;
    for (int j = 0; j < 3; j++)
        stButton(
            {x + j * 101, 78, 96, 33}, QStringList{"Сборка", "Электроны", "Спектр"}[j],
            [this, j] { stChooseTab(j); }, w.tab == j);
    rule(x, 125, width() - 21, 125);
}
void stElectronicControls() {
    auto &w = *studio;
    int x = width() - side + 21, r = width() - 21;
    int y = 142;
    for (int j = 0; j < 2; j++) {
        stButton(
            {x + j * 152, y, 146, 33}, QString("GFN%1-xTB").arg(j + 1), [&w, j] { w.switchModel(j + 1); },
            w.model == j + 1);
    }
    y += 48;
    if (w.atoms.empty()) {
        label(x, y + 20, "Добавь атом на вкладке «Сборка»", 14, muted);
        return;
    }
    for (int j = 0; j < 2; j++) {
        stButton(
            {x + j * 152, y, 146, 33}, QStringList{"Плотность", "Орбиталь"}[j], [&w, j] { w.moView = j; },
            w.moView == bool(j));
    }
    y += 49;
    if (w.moView) {
        int index = w.orbital();
        stButton(
            {x, y, 32, 32}, "−", [&w, index] { w.moOffset = std::max(0, index - 1) - w.surface.homo; },
            false, "Предыдущая орбиталь", 16);
        stButton(
            {x + 38, y, 106, 32}, "HOMO", [&w] { w.moOffset = 0; }, index == w.surface.homo,
            "Верхняя занятая");
        if (w.surface.homo + 1 < int(w.surface.levels.size()))
            stButton(
                {r - 144, y, 106, 32}, "LUMO", [&w] { w.moOffset = 1; }, index == w.surface.homo + 1,
                "Нижняя свободная");
        stButton(
            {r - 32, y, 32, 32}, "+",
            [&w, index] {
                w.moOffset = std::min(int(w.surface.levels.size()) - 1, index + 1) - w.surface.homo;
            },
            false, "Следующая орбиталь", 16);
        y += 54;
        label(x, y, "№ " + QString::number(index + 1) + "   ·   " + number(w.surface.occ[index], 2) + " e⁻",
              13, muted);
        right(r, y, number(w.surface.levels[index], 3) + " эВ", 14, ink, 600);
    } else {
        y += 11;
        label(x, y, "Валентные электроны", 14, muted);
        right(r, y, QString::number(w.electrons()), 14, highlight, 600);
        y += 32;
        label(x, y, "Базисные функции", 14, muted);
        right(r, y, QString::number(w.surface.levels.size()), 14, ink, 600);
    }
    y += 37;
    label(x, y, w.section ? "Шкала цвета" : "Изоуровень", 13, muted);
    right(r, y, number(w.iso(), 3) + (w.moView ? "  a₀⁻³ᐟ²" : "  e⁻/a₀³"), 13, highlight, 600);
    y += 23;
    stBar(stIso, x + 5, r - 5, y, log(w.iso() / (w.moView ? .012 : .002)) / log(w.moView ? 20. : 55.),
          highlight);
    y += 22;
    stButton(
        {x, y, 146, 32}, w.section ? "Сечение" : "Объём",
        [&w] {
            w.section = !w.section;
            w.cut = 0;
        },
        w.section, "Переключить объём и плоскость");
    stButton({r - 146, y, 146, 32}, "Ядра", [&w] { w.showNuclei = !w.showNuclei; }, w.showNuclei);
    y += 55;
    if (w.section) {
        label(x, y, "Смещение сечения", 13, muted);
        right(r, y, number(w.cut, 2) + " Å", 13, gold, 600);
        y += 22;
        stBar(stCut, x + 5, r - 5, y, .5 + w.cut / w.lens.span, gold);
    }
    y += 9;
    rule(x, y, r, y);
    y += 27;
    label(x, y, "Одна геометрия", 15, ink, 650);
    y += 32;
    int col[] = {r - 87, r};
    for (int i = 0; i < 2; i++)
        right(col[i], y, QString("GFN%1").arg(i + 1), 13, w.model == i + 1 ? highlight : muted, 600);
    const auto *alt = w.otherSurface();
    QStringList names = {"Диполь, D", "Зазор, эВ", "Fₘₐₓ, эВ/Å",
                         w.active() ? "Заряд " + w.tag(w.selected) + ", e" : "Заряд, e"};
    for (int row = 0; row < 4; ++row) {
        y += 26;
        label(x, y, names[row], 13, muted);
        for (int i = 0; i < 2; i++) {
            auto *v = i + 1 == w.model ? &w.surface : alt;
            QString value = "—";
            if (v) {
                int j = v->homo;
                if (row == 0)
                    value = number(v->dipole.norm(), 3);
                if (row == 1 && j + 1 < int(v->levels.size()))
                    value = number(v->levels[j + 1] - v->levels[j], 3);
                if (row == 2)
                    value = number(v->maxForce(w.atoms), 3);
                if (row == 3 && w.active())
                    value = number(v->charges[w.selected], 3);
            }
            right(col[i], y, value, 13, w.model == i + 1 ? highlight : ink, 600);
        }
    }
    if (!alt)
        label(x, y + 27, "Вторая модель не сошлась", 12, gold);
    else if (w.electrons() % 2 != 0)
        label(x, y + 27, "Нечётное число e⁻   ·   спин не уточнён", 12, gold);
    if (w.count() == 2 && w.atoms[0].type == 0 && w.atoms[1].type == 0 && alt) {
        double distance = (w.atoms[0].r - w.atoms[1].r).norm();
        if (distance >= h.minR && distance <= h.maxR) {
            stFciButton = {x, y + 20, 298, 31};
            stButton(
                stFciButton, "H₂ при том же R   →   FCI / cc-pVQZ",
                [this, distance] {
                    setPage(2);
                    setQuality(true);
                    h.triplet = false;
                    h.place(distance);
                    paths[0].clear();
                    paths[1].clear();
                    redrawQ();
                },
                false, "Водород в синглетном состоянии. Передаётся только расстояние.", 12);
        }
    }
}
