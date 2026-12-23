// Drive the actual widgets and Vulkan paths. No mock renderer or mouse state.
int stTest() {
    ticker.stop();
    resize(1200, 780);
    auto check = [](bool ok, const char *msg) {
        if (!ok)
            throw std::runtime_error(msg);
    };
    auto send = [this](QEvent::Type type, QPoint xy, Qt::MouseButton button, Qt::MouseButtons buttons,
                       Qt::KeyboardModifiers mods) {
        QMouseEvent event(type, xy, xy, button, buttons, mods);
        QApplication::sendEvent(this, &event);
    };
    auto dragMouse = [&](QPoint a, QPoint b, Qt::KeyboardModifiers mods = Qt::NoModifier,
                         Qt::MouseButton button = Qt::LeftButton) {
        grab();
        send(QEvent::MouseButtonPress, a, button, button, mods);
        if (a != b)
            send(QEvent::MouseMove, b, Qt::NoButton, button, mods);
        send(QEvent::MouseButtonRelease, b, button, Qt::NoButton, mods);
    };
    auto click = [&](int x, int y) { dragMouse({x, y}, {x, y}); };
    auto press = [this](int code, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        QKeyEvent event(QEvent::KeyPress, code, mods);
        QApplication::sendEvent(this, &event);
    };
    click(658, 30);
    check(page == 4 && studio, "workshop tab");
    auto &w = *studio;
    int x = width() - side + 21;
    auto onAtom = [&](int id) { return w.lens.project(w.position(id)).toPoint(); };
    click(x + 245, 646);
    check(w.atoms.empty(), "clear scene");
    click(x + 222, 281);
    check(w.element == 4, "oxygen palette");
    grab();
    for (chem::V point : std::array{chem::V(0, .4, 0), chem::V(-.845, -.35, 0), chem::V(.845, -.35, 0)}) {
        auto xy = w.lens.project(point).toPoint();
        click(xy.x(), xy.y());
        click(x + 20, 281);
    }
    check(chem::formula(w.atoms) == "H₂O", "build from empty");
    click(x + 42, 198);
    check(w.tool == chem::Workshop::Move, "select tool");
    auto a = w.atoms.back().r;
    auto point = onAtom(2);
    dragMouse(point, point + QPoint(0, -23), Qt::ShiftModifier);
    check(w.atoms.back().r[2] > a[2] + .05, "3D drag");
    press(Qt::Key_Z, Qt::ControlModifier);
    check(w.atoms.back().r == a, "undo move");
    press(Qt::Key_Y, Qt::ControlModifier);
    check(w.atoms.back().r != a, "redo move");
    press(Qt::Key_Delete);
    check(w.atoms.size() == 2, "delete atom");
    press(Qt::Key_Z, Qt::ControlModifier);
    check(w.atoms.size() == 3, "restore atom");
    click(x + 245, 198);
    for (int i : {1, 0, 2}) {
        auto p = onAtom(i);
        click(p.x(), p.y());
    }
    check(w.measure == std::vector<int>({1, 0, 2}), "ruler");
    press(Qt::Key_Escape);
    point = onAtom(1);
    dragMouse(point, point + QPoint(32, 0), Qt::ControlModifier);
    check(chem::kinetic(w.atoms) > 0, "impulse");
    click(x + 45, 573);
    check(w.atoms[1].fixed, "pin");
    auto saved = w.atoms[1].r;
    press(Qt::Key_Period);
    check(w.atoms[1].r == saved, "stationary pin");
    click(x + 45, 573);
    press(Qt::Key_M);
    int ticks = 0;
    while (w.busy() && ticks++ < 360)
        stTick();
    check(w.search && w.surface.maxForce(w.atoms) < .001, "relaxation");
    w.warm(300);
    press(Qt::Key_Space);
    for (int i = 0; i < 4; ++i)
        stTick();
    press(Qt::Key_Space);
    grab();
    check(w.current > 0 && stTimeline.isValid(), "timeline");
    int last = int(w.log.size()) - 1;
    click(stTimeline.left(), stTimeline.center().y());
    check(!w.current, "rewind");
    press(Qt::Key_R);
    while (w.busy())
        stTick();
    check(w.current == last, "replay");
    press(Qt::Key_Left);
    press(Qt::Key_Period);
    check(w.alternative.size() == w.log.size(), "branch");
    press(Qt::Key_B);
    auto atoms = w.atoms;
    click(x + 149, 94);
    check(w.tab == 1, "electron tab");
    QImage image = grab().toImage();
    click(x + 34, 155);
    check(w.model == 1 && w.atoms == atoms, "same geometry");
    click(x + 201, 202);
    check(w.moView && grab().toImage() != image, "orbital");
    click(x + 149 + 70, 254);
    check(w.orbital() == w.surface.homo + 1, "LUMO");
    grab();
    click(stIso.center().x(), stIso.center().y());
    check(w.amplitudeIso < .065, "isovalue slider");
    click(x + 60, 379);
    check(w.section, "section switch");
    grab();
    click(stCut.left() + 6, stCut.y() + 4);
    check(w.cut < 0, "slice slider");
    w.load(6);
    stRefresh();
    grab();
    click(x + 115, stFciButton.center().y());
    check(page == 2 && h.high && std::abs(h.r - .76) < 1e-12, "H2 FCI bridge");
    press(Qt::Key_5);
    w.switchModel(2);
    w.load(1);
    stRefresh();
    click(x + 251, 94);
    check(w.tab == 2, "modes panel");
    click(x + 45, 208);
    ticks = 0;
    while (w.busy() && ticks++ < 160)
        stTick();
    check(w.spectrumReady() && w.harmonic.modes.size() == 3, "mode analysis");
    grab();
    check(stPeakX.size() == 3, "IR lines");
    click(stPeakX.back(), stPeaks.center().y());
    check(w.chosen == 2, "IR selection");
    click(x + 49, 558);
    check(chem::waterKind(w.atoms) == 1 && w.spectrumReady(), "isotope switch");
    click(x + 103, 441);
    check(w.tab == 0 && w.busy() && std::abs(chem::kinetic(w.atoms) - .05) < 1e-9, "excite");
    w.stop();
    resize(1060, 730);
    for (int t : {0, 1, 2}) {
        stChooseTab(t);
        auto im = grab().toImage();
        check(!im.isNull() && im.size() == size(), "compact layout");
        for (const auto &button : buttons)
            check(rect().contains(button.rect), "control outside window");
    }
    for (int key : {Qt::Key_1, Qt::Key_2, Qt::Key_3, Qt::Key_4, Qt::Key_5}) {
        press(key);
        grab();
        check(page == std::array{1, 2, 0, 3, 4}[key - Qt::Key_1], "page shortcut");
    }
    std::fprintf(stderr, "Workshop UI OK · %s · %s\n", qPrintable(renderer.name),
                 qPrintable(w.integrator.backend));
    return 0;
}
