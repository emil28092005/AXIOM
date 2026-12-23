// Workshop controls reuse Lab's layout primitives and Vulkan device.
std::unique_ptr<chem::Workshop> studio;
bool stDirty = true;
int stDrag = -1, stDelay = 0;
chem::V stOrigin;
bool stChanged = false;
QPointF stPan;
QString stCaption, stChapter;
void stRefresh() {
    stDirty = true;
    update();
}
void stButton(QRect rect, QString title, Action a, bool active = false, QString hint = {}, int size = 13,
              bool strong = false) {
    button(
        rect, title,
        [this, a] {
            a();
            stRefresh();
        },
        active, hint, size, strong);
}
void stMenu(QPoint pos, QStringList names, std::function<void(int)> action) {
    bool running = ticker.isActive();
    ticker.stop();
    QMenu menu(this);
    menu.setStyleSheet("QMenu{background:#152131;color:#e1edfa;border:1px solid "
                       "#31445b;padding:5px;font:14px 'Noto Sans';}QMenu::item{padding:8px 33px 8px "
                       "12px;}QMenu::item:selected{background:#23494c;color:#80fce2;}");
    for (int i = 0; i < names.size(); ++i)
        menu.addAction(names[i])->setData(i);
    if (auto *item = menu.exec(mapToGlobal(pos)))
        action(item->data().toInt());
    if (running)
        ticker.start();
    cursor = {-1, -1};
    stRefresh();
}
#include "files.inc"
void stGallery() {
    QStringList menu;
    for (auto &pr : chem::presets())
        menu << pr.name + "   " + chem::formula(pr.atoms);
    stMenu({24, 119}, menu, [this](int i) { studio->load(i); });
}
#include "electrons.inc"
#include "spectrum.inc"
void stDrawScene() {
    auto &w = *studio;
    w.lens.resize(view);
    if (w.tab == 1)
        w.lens.px *= std::clamp(1.18 * w.lens.span / (w.lens.span + 1.5), .67, .98);
    if (stDirty || frame.size() != view.size()) {
        double aa =
            (w.tab == 1 && !renderer.name.contains("llvmpipe") && !w.busy() && !w.turning && stDrag < 0)
                ? 1.7
                : 1.;
        double k = std::min(aa, 3500. / std::max(view.width(), view.height()));
        bool cloud = w.tab == 1 && w.count();
        auto field = cloud ? w.field() : std::vector<float>();
        bool visible = !cloud || w.showNuclei;
        auto scene = visible ? w.scene() : std::vector<Ball>();
        if (cloud)
            for (auto &ball : scene)
                ball.r *= .62;
        frame = renderer
                    .draw({qRound(view.width() * k), qRound(view.height() * k), 0, cloud ? -1 : w.selected,
                           float(w.lens.px * k), visible ? float(w.count()) : 0.f, float(w.iso()),
                           cloud ? (w.section ? -3.f : -2.f) : -1.f},
                          scene, cloud ? &field : nullptr)
                    .copy();
        stDirty = false;
    }
    pen->setRenderHint(QPainter::SmoothPixmapTransform, true);
    pen->drawImage(view, frame);
    pen->save();
    pen->setClipRect(view);
    auto place = [&](int i) { return w.lens.project(w.position(i)); };
    auto badge = [&](QPointF pt, QString str, QColor c, int wide = 92) {
        QRect r(pt.x() - wide / 2, pt.y() - 14, wide, 28);
        box(r, QColor(12, 21, 32, 229), 7, QColor("#35475c"));
        txt(r, str, 13, c, 600, Qt::AlignCenter);
    };
    if (w.tool == chem::Workshop::Measure) {
        auto &ids = w.measure;
        for (int j = 1; j < int(ids.size()); j++) {
            QPointF a = place(ids[j - 1]), b = place(ids[j]);
            pen->setPen(QPen(highlight, 1.5, Qt::DashLine));
            pen->drawLine(a, b);
            badge((a + b) / 2, number((w.atoms[ids[j - 1]].r - w.atoms[ids[j]].r).norm(), 3) + " Å",
                  highlight, 85);
        }
        if (ids.size() == 3) {
            auto a = (w.atoms[ids[0]].r - w.atoms[ids[1]].r).unit(),
                 b = (w.atoms[ids[2]].r - w.atoms[ids[1]].r).unit();
            badge(place(ids[1]) + QPointF(0, -32),
                  number(acos(std::clamp(a.dot(b), -1., 1.)) * 180 / M_PI, 2) + "°", gold, 82);
        }
    }
    for (int i = 0; i < w.count(); ++i) {
        auto &a = w.atoms[i];
        auto center = place(i);
        if ((w.tab == 1 && w.section && w.showNuclei) || w.labels || a.fixed ||
            std::find(w.measure.begin(), w.measure.end(), i) != w.measure.end())
            badge(center, w.tag(i) + (a.fixed ? "  •" : ""), a.fixed ? gold : ink, 62);
        bool showing = w.tab == 2 && w.arrows && w.spectrumReady();
        if ((w.forces && !a.fixed) || showing) {
            auto f = showing ? w.displacement(i) * .56
                             : w.surface.forces[i] * (.79 / std::max(.2, w.surface.maxForce(w.atoms)));
            auto end = w.lens.project(w.position(i) + f);
            auto d = end - center;
            double len = std::hypot(d.x(), d.y());
            if (len < 3)
                continue;
            auto u = d / len;
            pen->setPen(QPen(gold, 2.3, Qt::SolidLine, Qt::RoundCap));
            pen->drawLine(center, end);
            for (int sign : {-1, 1})
                pen->drawLine(end, end - u * 8 + QPointF(-u.y(), u.x()) * 4 * sign);
        }
    }
    if (w.atoms.empty()) {
        txt(view.translated(0, -14), "Выбери элемент и щёлкни в поле", 21, ink, 600, Qt::AlignCenter);
        txt(view.translated(0, 17), "Следующий атом появится на глубине выбранного", 14, muted, 500,
            Qt::AlignCenter);
    }
    if (stDrag == 4) {
        rule(start.x(), start.y(), cursor.x(), cursor.y(), gold, 2);
        dot(cursor.x(), cursor.y(), 4, gold);
    }
    pen->restore();
    int r = view.width() - 22, base = view.bottom() - 40;
    stButton(
        {22, 81, 126, 34}, stChapter.isEmpty() ? "Примеры  ▾" : stChapter, [this] { stGallery(); },
        !stChapter.isEmpty());
    QFont heading("Noto Sans");
    heading.setPixelSize(17);
    heading.setWeight(QFont::DemiBold);
    label(166, 98,
          QFontMetrics(heading).elidedText(w.name + (w.count() ? "   /   " + chem::formula(w.atoms) : ""),
                                           Qt::ElideRight, r - 335),
          17, ink, 650);
    if (w.tab != 2 && w.log.size() > 1) {
        int y = 127;
        stButton(
            {22, y, 83, 31}, w.motion == chem::Workshop::Replay ? "Стоп" : "Повтор", [&w] { w.replay(); },
            w.motion == chem::Workshop::Replay, "Показать запись   R");
        if (!w.alternative.empty()) {
            stButton(
                {112, y, 107, 31}, "Варианты", [&w] { w.swapBranch(); }, true,
                "Поменять траектории местами   B");
        }
        label(23, y + 51, QString("Кадр %1 / %2").arg(w.current + 1).arg(w.log.size()), 12, muted, 550);
    }
    right(r, 92, QString("GFN%1-xTB").arg(w.model), 14, highlight, 650);
    right(r, 114, QString("%1 атом.   ·   %2 вал. e⁻").arg(w.count()).arg(w.electrons()), 13, muted);
    double step = 1;
    while (step * w.lens.px > 144)
        step *= .5;
    while (step * w.lens.px < 54)
        step *= 2;
    int x = 23 + qRound(step * w.lens.px);
    label(23, base - 10, QString::number(step, 'g', 3) + " Å", 12, muted);
    rule(23, base + 6, x, base + 6, ink);
    for (int a : {23, x})
        rule(a, base + 2, a, base + 10, ink);
    QString hint = w.tool == chem::Workshop::Add       ? "Щелчок в поле добавит " + chem::symbol(w.element)
                   : w.tool == chem::Workshop::Measure ? "Выбери 2 атома для длины или 3 для угла"
                                                       : "Тяни атом  ·  Shift — глубина  ·  Фон — поворот";
    if (w.tab == 2) {
        hint = w.spectrumReady() ? (w.harmonic.modes[w.chosen].frequency < 0
                                        ? "Стрелки показывают неустойчивое направление"
                                        : "Форма колебания  ·  амплитуда увеличена")
                                 : "Выбери атом для замены изотопа";
    }
    if (!stCaption.isEmpty()) {
        txt({150, base - 17, r - 326, 35}, stCaption, 14, ink, 600, Qt::AlignCenter);
    } else if (w.tab == 1 && w.count()) {
        if (w.moView) {
            int left = (r - 250) / 2;
            dot(left, base, 5, highlight);
            label(left + 12, base, "ψ > 0", 13, muted, 600);
            dot(left + 87, base, 5, coral);
            label(left + 99, base, "ψ < 0", 13, muted, 600);
            label(left + 180, base, "Фаза орбитали", 13, muted, 500);
        } else
            txt({160, base - 16, r - 342, 34},
                w.section ? "Сечение валентной плотности" : "Валентная электронная плотность", 13,
                QColor("#61dfea"), 550, Qt::AlignCenter);
    } else
        txt({160, base - 16, r - 342, 34}, hint, 12, muted, 500, Qt::AlignCenter);
    stButton({r - 166, base - 16, 78, 34}, "Вращать", [&w] { w.turning = !w.turning; }, w.turning);
    stButton({r - 81, base - 16, 81, 34}, "В центр", [&w] { w.lens.fit(w.atoms); });
}
void stEditor() {
    auto &w = *studio;
    int x = width() - side + 21, r = width() - 21, y = 155;
    auto action = [&](int pos, QString t, Action f, bool active = false) {
        stButton({x + pos * 101, y, 95, 33}, t, f, active);
    };
    label(x, y, "Инструменты", 16, ink, 650);
    stButton({r - 74, y - 16, 34, 30}, "↶", [&w] { w.undo(false); }, false, "Отменить   Ctrl+Z", 18);
    stButton({r - 34, y - 16, 34, 30}, "↷", [&w] { w.undo(true); }, false, "Повторить   Ctrl+Y", 18);
    y += 28;
    for (int i = 0; i < 3; i++)
        action(
            i, QStringList{"Выбор", "Добавить", "Линейка"}[i],
            [&w, i] {
                w.tool = chem::Workshop::Tool(i);
                w.measure.clear();
            },
            w.tool == i);
    y += 57;
    label(x, y, "Элементы", 14, muted, 600);
    right(r, y, QString("%1 / 32").arg(w.count()), 12, muted);
    y += 18;
    for (int i = 0; i < 6; i++) {
        QRect b(x + 51 * i, y, 43, 46);
        stButton(
            b, "",
            [&w, i] {
                w.element = i;
                w.tool = chem::Workshop::Add;
                w.measure.clear();
            },
            w.element == i && w.tool == chem::Workshop::Add, chem::elements[i].name);
        txt(b.translated(0, -3), chem::symbol(i), 17, ink, 650, Qt::AlignCenter);
        int c = b.center().x();
        rule(c - 7, y + 36, c + 7, y + 36, QColor(chem::elements[i].color), 3);
    }
    y += 68;
    rule(x, y, r, y);
    y += 30;
    if (w.active()) {
        auto a = w.atoms[w.selected];
        auto &el = a.element();
        dot(x + 8, y, 7, QColor(el.color));
        label(x + 25, y, el.name, 17, ink, 650);
        right(r, y, w.tag(w.selected), 15, highlight, 600);
        y += 33;
        label(x, y, "Заряд", 13, muted);
        right(r, y, number(w.surface.charges[w.selected], 3) + " e", 14);
        y += 25;
        label(x, y, "Сила", 13, muted);
        right(r, y, number(w.surface.forces[w.selected].norm(), 3) + " эВ/Å", 14);
        y += 26;
        for (int k = 0; k < 3; k++) {
            label(x, y + 16, QString("XYZ").mid(k, 1), 13, muted, 650);
            stButton(
                {x + 34, y, 34, 31}, "−",
                [&w, k] {
                    auto p = w.atoms[w.selected].r;
                    p[k] -= .05;
                    w.relocate(p);
                },
                false, "−0,05 Å", 16);
            QRect value(x + 75, y, 147, 31);
            if (value.contains(cursor))
                box(value, QColor("#1c3040"));
            txt(value, number(a.r[k], 3) + " Å", 14, ink, 550, Qt::AlignCenter, true);
            buttons.push_back({value,
                               [this, &w, k] {
                                   w.stop();
                                   bool accepted = false;
                                   double entry = QInputDialog::getDouble(
                                       this, "Координата в ангстремах",
                                       w.tag(w.selected) + "   /   " + QString("XYZ").mid(k, 1),
                                       w.atoms[w.selected].r[k], -250., 250., 6, &accepted,
                                       Qt::WindowFlags(), .05);
                                   if (accepted) {
                                       auto pos = w.atoms[w.selected].r;
                                       pos[k] = entry;
                                       w.relocate(pos);
                                       stRefresh();
                                   }
                               },
                               "Ввести точное значение, Å"});
            stButton(
                {r - 34, y, 34, 31}, "+",
                [&w, k] {
                    auto p = w.atoms[w.selected].r;
                    p[k] += .05;
                    w.relocate(p);
                },
                false, "+0,05 Å", 16);
            y += 38;
        }
        y += 4;
        action(0, a.fixed ? "Открепить" : "Закрепить", [&w] { w.pin(); }, a.fixed);
        action(1, "Заменить", [this, &w] {
            QStringList names;
            for (auto &e : chem::elements)
                names << QString::fromUtf8(e.name);
            stMenu(cursor, names, [&w](int i) { w.substitute(i); });
        });
        action(2, "Удалить", [&w] { w.erase(); });
        y += 51;
    } else {
        label(x, y, "Атом не выбран", 15, muted);
        y += 34;
    }
    rule(x, y, r, y);
    y += 22;
    action(0, "Подписи", [&w] { w.labels = !w.labels; }, w.labels);
    action(1, "Силы", [&w] { w.forces = !w.forces; }, w.forces);
    action(2, "Очистить", [&w] { w.load(chem::presets().size() - 1); });
}
#include "plots.inc"
void stLinks(int y, int r) {
    auto &w = *studio;
    label(24, y, "Окружение атома", 16, ink, 650);
    if (!w.active())
        return;
    label(198, y, w.tag(w.selected), 14, highlight, 600);
    right(r, y, "Порядок связи по Вибергу", 13, muted);
    y += 19;
    auto list = w.neighbours(w.selected);
    double peak = 1;
    for (int j : list)
        peak = std::max(peak, w.surface.order(w.selected, j));
    for (int i = 0; i < std::min((height() - y) / 24, int(list.size())); i++) {
        int j = list[i];
        auto &atom = w.atoms[j];
        int b = y + 12;
        rule(24, y, r, y);
        dot(30, b, 5, QColor(atom.element().color));
        label(44, b, w.tag(j), 13);
        right(r * .35, b, number((atom.r - w.atoms[w.selected].r).norm(), 3) + " Å", 13);
        double f = w.surface.order(w.selected, j);
        rule(int(r * .47), b, r - 73, b, line, 4);
        rule(int(r * .47), b, int(r * .47 + std::clamp(f / peak, 0., 1.) * (r * .53 - 73)), b, highlight,
             4);
        right(r, b, number(f, 3), 13, highlight, 600);
        y += 24;
    }
}
void stPaint() {
    auto &w = *studio;
    pen->fillRect(rect(), bg);
    title();
    view = {0, 62, width() - side, height() - 62 - std::clamp(height() / 4, 205, 241)};
    stDrawScene();
    stPeaks = {};
    if (w.tab == 2)
        stSpectrum();
    else
        stBottom();
    pen->fillRect(view.width(), 62, side, height() - 62, panel);
    rule(view.width(), 62, view.width(), height());
    stCut = {};
    stIso = {};
    stSwitch();
    if (w.tab == 0)
        stEditor();
    else if (w.tab == 1)
        stElectronicControls();
    else
        stModeControls();
    if (height() > 765 || w.tab != 1 || !w.section)
        label(view.width() + 21, height() - 23,
              w.integrator.backend + "   /   Vulkan   /   " + renderer.name, 11, soft);
    if (w.toast()) {
        int sz = std::min(view.width() - 36, 580);
        QRect a((view.width() - sz) / 2, view.bottom() - 120, sz, 46);
        box(a, panel, 9, line);
        txt(a, w.message.left(78), 13, gold, 550, Qt::AlignCenter);
    }
}
void stPress(QMouseEvent *e) {
    auto &w = *studio;
    stDrag = -1;
    if (!stPeaks.isEmpty() && stPeaks.adjusted(-6, -6, 6, 6).contains(cursor) && !stPeakX.empty()) {
        auto i = std::min_element(stPeakX.begin(), stPeakX.end(), [this](int a, int b) {
            return abs(cursor.x() - a) < abs(cursor.x() - b);
        });
        w.choose(int(i - stPeakX.begin()));
        stRefresh();
        return;
    }
    if (stIso.contains(cursor) || stCut.contains(cursor)) {
        stDrag = stIso.contains(cursor) ? 5 : 6;
        stAdjust(stDrag, cursor.x());
        return;
    }
    if (!stTimeline.isEmpty() && stTimeline.adjusted(-6, -6, 6, 6).contains(cursor)) {
        stDrag = 3;
        w.seek(stIndex(cursor.x()));
        stRefresh();
        return;
    }
    if (!view.contains(cursor))
        return;
    if (e->button() != Qt::LeftButton) {
        stDrag = 2;
        stPan = w.lens.pan;
        return;
    }
    int hit = w.pick(cursor);
    if (hit >= 0) {
        w.select(hit);
        if (w.tab == 2) {
            stRefresh();
            return;
        }
        if (e->modifiers() & Qt::ControlModifier) {
            w.stop();
            stDrag = 4;
            stRefresh();
            return;
        }
        if (w.tool == chem::Workshop::Move) {
            w.stop();
            stDrag = 1;
            stOrigin = w.atoms[hit].r;
            stChanged = false;
            w.turning = false;
        }
    } else if (w.tool == chem::Workshop::Add) {
        double depth = w.active() ? w.lens.camera(w.atoms[w.selected].r)[2] : 0;
        w.insert(w.lens.at(cursor, depth));
    } else
        stDrag = 0;
    stRefresh();
}
void stMotion(QMouseEvent *e) {
    auto &w = *studio;
    QString tip;
    auto pointer = Qt::ArrowCursor;
    if (view.contains(cursor)) {
        int i = w.pick(cursor);
        pointer = i >= 0 ? Qt::SizeAllCursor : Qt::OpenHandCursor;
        if (i >= 0)
            tip = w.tag(i) + "    ·    " + number(w.surface.charges.at(i), 3) + " e";
        if (w.tool != chem::Workshop::Move)
            pointer = Qt::CrossCursor;
        if (i >= 0 && w.tab == 2)
            pointer = Qt::PointingHandCursor;
    }
    if (stPeaks.contains(cursor) || stTimeline.contains(cursor) || stIso.contains(cursor) ||
        stCut.contains(cursor))
        pointer = Qt::PointingHandCursor;
    for (auto &b : buttons)
        if (b.rect.contains(cursor)) {
            tip = b.hint;
            pointer = Qt::PointingHandCursor;
        }
    setToolTip(tip);
    setCursor(pointer);
    auto delta = cursor - last;
    auto d = cursor - start;
    if (stDrag == 0) {
        w.lens.yaw += delta.x() * .009;
        w.lens.pitch += delta.y() * .009;
    }
    if (stDrag == 1 && d.manhattanLength() > 2) {
        auto off =
            e->modifiers().testFlag(Qt::ShiftModifier) ? chem::V(0, 0, -d.y()) : chem::V(d.x(), -d.y(), 0);
        if (w.relocate(stOrigin + w.lens.inverse(off / w.lens.px), !stChanged))
            stChanged = true;
    }
    if (stDrag == 2)
        w.lens.pan = stPan + d;
    if (stDrag == 3)
        w.seek(stIndex(cursor.x()));
    if (stDrag == 5 || stDrag == 6)
        stAdjust(stDrag, cursor.x());
    last = cursor;
    if (stDrag >= 0)
        stRefresh();
    else
        update();
}
void stWheel(QWheelEvent *e) {
    auto &w = *studio;
    if (!view.contains(e->position().toPoint()))
        return;
    double before = w.lens.zoom;
    w.lens.zoom = std::clamp(before * pow(1.12, e->angleDelta().y() / 120.), .14, 6.);
    auto rel = e->position() - QRectF(view).center();
    w.lens.pan = rel + (w.lens.pan - rel) * (w.lens.zoom / before);
    stRefresh();
}
void stKey(QKeyEvent *e) {
    auto &w = *studio;
    if (e->matches(QKeySequence::Save) || e->matches(QKeySequence::Open)) {
        ticker.stop();
        stFileAction(e->matches(QKeySequence::Save) ? 1 : 0);
        ticker.start();
    } else if (e->matches(QKeySequence::Undo))
        w.undo(false);
    else if (e->matches(QKeySequence::Redo) ||
             (e->key() == Qt::Key_Y && e->modifiers().testFlag(Qt::ControlModifier)))
        w.undo(true);
    else if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace)
        w.erase();
    else if (e->key() == Qt::Key_Escape) {
        w.tool = chem::Workshop::Move;
        w.measure.clear();
    } else if (w.tab == 2 && e->key() == Qt::Key_Space) {
        if (w.spectrumReady())
            w.oscillate = !w.oscillate;
        else
            w.vibrate();
    } else if (w.tab == 2 && (e->key() == Qt::Key_Left || e->key() == Qt::Key_Right))
        w.choose(w.chosen + (e->key() == Qt::Key_Left ? -1 : 1));
    else if (e->key() == Qt::Key_Space)
        w.play();
    else if (e->key() == Qt::Key_R && w.tab != 2)
        w.replay();
    else if (e->key() == Qt::Key_B && w.tab != 2)
        w.swapBranch();
    else if (e->key() == Qt::Key_M) {
        w.stop();
        w.relax();
    } else if (e->key() == Qt::Key_Period) {
        w.stop();
        w.advance();
    } else if (e->key() == Qt::Key_Left)
        w.seek(w.current - 1);
    else if (e->key() == Qt::Key_Right)
        w.seek(w.current + 1);
    else if (e->key() == Qt::Key_End)
        w.seek(w.log.size() - 1);
    else if (e->key() == Qt::Key_Home && (e->modifiers() & Qt::ControlModifier))
        w.seek(0);
    else if (e->key() == Qt::Key_Home)
        w.lens.fit(w.atoms);
    else if (e->key() == Qt::Key_L)
        w.labels = !w.labels;
    else if (e->key() == Qt::Key_F)
        w.forces = !w.forces;
    else if (e->key() == Qt::Key_H || e->key() == Qt::Key_F1)
        stHelp();
    stRefresh();
}
void stHelp() {
    ticker.stop();
    QMessageBox box(this);
    box.setWindowTitle("Мастерская  ·  AXIOM");
    box.setText("Сборка и исследование молекулы");
    box.setInformativeText(
        "Выбери элемент и добавляй ядра щелчками по фону. Глубина совпадает с выбранным атомом. В режиме "
        "«Выбор» перетаскивай атомы, удерживай Shift для изменения глубины. Щелчок по числу X, Y или Z "
        "задаёт точную координату.\n\n"
        "Поворот — тяни фон, сдвиг — правой кнопкой, масштаб — колесом. В линейке выбери два атома или три "
        "для угла. Ctrl и перетаскивание атома задают скорость.\n\n"
        "M ищет минимум энергии. Пробел запускает и останавливает опыт. На графике выбери кадр. R "
        "повторяет запись, «Пуск» создаёт новый вариант. B меняет варианты местами.\n\n"
        "Во вкладке «Электроны» попробуй поменять изоуровень. Если сечение пустое, поверни молекулу или "
        "смести плоскость. «Спектр» показывает формы нормальных колебаний. Щёлкни по линии, затем выбери "
        "«Возбудить».\n\n"
        "Del — удалить, Ctrl+Z — отменить, Ctrl+S и Ctrl+O — сохранить и открыть. Esc возвращает "
        "инструмент выбора.");
    box.setDetailedText("Мастерская рассчитывает нейтральные системы GFN1/2-xTB с минимальным числом "
                        "неспаренных электронов. Это полуэмпирическая модель валентных электронов. При "
                        "разрыве связи или наличии радикалов возможны большие ошибки. Цилиндры показывают "
                        "пороговый критерий по порядку связи и расстоянию. Анимация спектра увеличивает "
                        "смещения. Физическая траектория начинается после возбуждения.");
    box.exec();
    ticker.start();
}
void stTick() {
    auto &w = *studio;
    if (!w.message.isEmpty() && !w.toast()) {
        w.message.clear();
        update();
    }
    bool slow = w.motion == chem::Workshop::Replay && w.search;
    if (!slow)
        stDelay = 0;
    if (w.busy() && (!slow || stDelay-- <= 0)) {
        if (slow)
            stDelay = 4;
        QElapsedTimer budget;
        budget.start();
        int limit = w.motion == chem::Workshop::Relaxing             ? 1
                    : w.motion == chem::Workshop::Replay && w.search ? 1
                                                                     : 4;
        for (int i = 0; i < limit && w.busy() && budget.elapsed() < 18; ++i)
            w.advance();
        stRefresh();
    }
    if (w.tab == 2 && w.oscillate) {
        w.animate();
        stRefresh();
    }
    if (w.turning) {
        w.lens.yaw += .009;
        stRefresh();
    }
}
int stDemo(QString dir) {
    ticker.stop();
    setPage(4);
    auto &w = *studio;
    auto save = [&](QString name) {
        stDirty = true;
        if (!grab().save(dir + "/" + name + ".png"))
            throw std::runtime_error("Screen capture failed");
    };
    save("editor");
    w.load(1);
    w.tool = chem::Workshop::Measure;
    w.measure = {1, 0, 2};
    w.selected = 2;
    save("water");
    w.load(2);
    w.forces = true;
    save("stretched");
    w.relax();
    while (w.busy())
        w.advance();
    w.tool = chem::Workshop::Measure;
    w.measure = {1, 0, 2};
    w.forces = false;
    w.message.clear();
    save("minimum");
    w.exportXYZ(dir + "/water.xyz", false);
    w.warm(300);
    for (int i = 0; i < 518; ++i)
        w.advance();
    w.forces = true;
    w.tool = chem::Workshop::Move;
    save("dynamics");
    w.load(0);
    stChooseTab(1);
    save("cloud");
    w.moView = true;
    save("orbital");
    w.load(9);
    w.moView = true;
    w.lens.yaw = .25;
    w.lens.pitch = .84;
    save("benzene");
    w.load(1);
    w.lens.zoom = .93;
    w.moView = false;
    w.section = true;
    w.showNuclei = false;
    save("slice");
    resize(1060, 730);
    w.moView = true;
    w.lens.pitch = .8;
    save("compact");
    resize(1400, 890);
    w.load(1);
    stChooseTab(2);
    w.vibrate();
    while (w.busy())
        w.advance();
    w.phase = 1.25;
    save("vibrations");
    w.changeIsotope(true);
    w.phase = .9;
    save("isotopes");
    resize(1060, 730);
    w.choose(2);
    w.phase = 1.7;
    save("small-spectrum");
    w.choose(0);
    w.saveStudy(dir + "/heavy-water.axiom");
    w.exportCSV(dir + "/heavy-water.csv", true);
    resize(1400, 890);
    w.load(0);
    w.vibrate();
    while (w.busy())
        w.advance();
    w.choose(11);
    w.phase = .6;
    save("ethanol-modes");
    w.load(10);
    stChooseTab(0);
    w.forces = true;
    w.relax();
    while (w.busy())
        w.advance();
    w.seek(0);
    w.message.clear();
    w.saveStudy(dir + "/assemble.axiom");
    save("assemble");
    w.load(11);
    stChooseTab(2);
    w.vibrate();
    while (w.busy())
        w.advance();
    w.saveStudy(dir + "/ammonia.axiom");
    save("saddle");
    w.escapeSaddle(1.);
    while (w.busy())
        w.advance();
    w.message.clear();
    w.phase = 0;
    save("pyramid");
    w.demoBranch();
    w.exportCSV(dir + "/branches.csv");
    w.exportXYZ(dir + "/branches.xyz", true);
    w.saveStudy(dir + "/branches.axiom");
    w.load(1);
    w.openStudy(dir + "/branches.axiom");
    w.message.clear();
    save("branches");
    resize(1060, 730);
    save("branches-small");
    return 0;
}
