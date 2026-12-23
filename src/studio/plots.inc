QRect stTimeline;
int stIndex(int x) const {
    auto &w = *studio;
    double ratio = std::clamp((x - stTimeline.x()) / double(std::max(stTimeline.width() - 1, 1)), 0., 1.);
    if (w.search || w.log.size() < 2)
        return qRound(ratio * (w.log.size() - 1));
    auto &frames = w.log;
    double t = frames.front().time + ratio * (frames.back().time - frames.front().time);
    auto pos = std::lower_bound(frames.begin(), frames.end(), t,
                                [](auto &f, double value) { return f.time < value; });
    int i = std::min(int(pos - frames.begin()), int(frames.size()) - 1);
    return i > 0 && t - frames[i - 1].time < frames[i].time - t ? i - 1 : i;
}
void stEnergies(int y, int r) {
    auto &w = *studio;
    auto &a = w.log[w.current];
    auto &zero = w.log.front();
    label(24, y, w.search ? "Оптимизация" : "Энергия", 15, ink, 650);
    label(w.search ? 161 : 112, y, "ΔU  " + number(a.u - zero.u, 4) + " эВ", 13, highlight, 600);
    if (w.search) {
        label(324, y, "Fₘₐₓ  " + number(a.force, 5) + " эВ/Å", 13, gold, 600);
    } else {
        label(256, y, "K  " + number(a.k, 4) + " эВ", 13, gold, 600);
        label(385, y, "ΔE  " + number(a.total() - zero.total(), 5) + " эВ", 13, blue, 600);
    }
    right(r, y, w.search ? QString("Шаг %1").arg(w.current) : number(a.time, 2) + " фс", 16, ink, 650);
    if (!w.search && r > 860)
        right(r - 130, y, number(w.temperature(), 0) + " K", 13, muted);
    stTimeline = {87, y + 24, r - 87, height() - y - 53};
    auto &plot = stTimeline;
    double low = 0, high = 0;
    auto val = [&](const chem::Frame &f, int curve) {
        return curve == 0 ? f.u - zero.u : curve == 1 ? f.k : f.total() - zero.total();
    };
    int count = w.search ? 1 : 3;
    for (auto &f : w.log)
        for (int k = 0; k < count; ++k) {
            double v = val(f, k);
            low = std::min(low, v);
            high = std::max(high, v);
        }
    for (auto &f : w.alternative) {
        double delta = f.total() - zero.total();
        low = std::min(low, delta);
        high = std::max(high, delta);
    }
    if (high - low < 1e-6) {
        high += .01;
        low -= .01;
    }
    auto atTime = [&](double t) {
        return plot.left() +
               (plot.width() - 1) * (t - zero.time) / std::max(1.e-12, w.log.back().time - zero.time);
    };
    auto x = [&](int i) {
        return w.search ? plot.left() + double(i) * (plot.width() - 1) / std::max(int(w.log.size()) - 1, 1)
                        : atTime(w.log[i].time);
    };
    auto screen = [&](double value) {
        return plot.bottom() - (plot.height() - 1) * (value - low) / (high - low);
    };
    auto stamp = [&](int i) { return w.search ? QString::number(i) : number(w.log[i].time, 2) + " фс"; };
    for (int i = 0; i <= 2; i++) {
        double v = low + (high - low) * i / 2;
        int yy = qRound(screen(v));
        rule(plot.x(), yy, r, yy, line);
        right(plot.x() - 11, yy, number(v, 3), 11, muted);
    }
    for (int j = 0; j < 6; j++) {
        double xx = plot.left() + (plot.width() - 1) * j / 5.;
        rule(qRound(xx), plot.top(), qRound(xx), plot.bottom(), line);
    }
    if (w.log.size() < 2) {
        txt(plot, "Нажми «Пуск» или задай начальную температуру", 13, muted, 500, Qt::AlignCenter);
        return;
    }
    QColor curveColors[] = {highlight, gold, blue};
    for (int k = 0; k < count; k++) {
        QPainterPath path;
        for (int i = 0; i < int(w.log.size()); i++) {
            QPointF p(x(i), screen(val(w.log[i], k)));
            if (i == 0)
                path.moveTo(p);
            else
                path.lineTo(p);
        }
        pen->setBrush(Qt::NoBrush);
        pen->setPen(QPen(curveColors[k], k == 2 ? 1.4 : 1.7));
        pen->drawPath(path);
        if (w.search) {
            path.lineTo(r, plot.bottom());
            path.lineTo(plot.left(), plot.bottom());
            path.closeSubpath();
            QLinearGradient grad(0, plot.top(), 0, plot.bottom());
            grad.setColorAt(0, QColor(83, 235, 203, 58));
            grad.setColorAt(1, QColor(83, 235, 203, 5));
            pen->fillPath(path, grad);
        }
    }
    if (!w.alternative.empty()) {
        pen->save();
        pen->setClipRect(plot.adjusted(0, -3, 0, 3));
        QPainterPath reference;
        bool first = true;
        for (auto &f : w.alternative) {
            QPointF p(atTime(f.time), screen(f.total() - zero.total()));
            if (first)
                reference.moveTo(p);
            else
                reference.lineTo(p);
            first = false;
        }
        pen->setPen(QPen(coral, 1.75, Qt::DashLine));
        pen->setBrush(Qt::NoBrush);
        pen->drawPath(reference);
        pen->restore();
    }
    int mark = qRound(x(w.current));
    if (mark < r - 2) {
        pen->fillRect(QRect(mark, plot.top(), r - mark, plot.height()), QColor(8, 14, 24, 130));
    }
    rule(mark, plot.top() - 4, mark, plot.bottom() + 4, muted);
    for (int i = 0; i < count; ++i)
        dot(mark, qRound(screen(val(a, i))), 4, curveColors[i]);
    label(plot.left(), height() - 14, stamp(0), 11, muted);
    right(r, height() - 14, stamp(w.log.size() - 1), 11, muted);
    txt({plot.x(), height() - 26, plot.width(), 24},
        w.search                 ? "Шаги поиска минимума"
        : !w.alternative.empty() ? "Пунктир — ΔE второго запуска"
                                 : "Перетащи метку времени",
        11, w.alternative.empty() ? muted : coral, 450, Qt::AlignCenter);
}
void stBottom() {
    auto &w = *studio;
    int y = view.bottom() + 1, r = view.width() - 22;
    pen->fillRect(0, y, view.width(), height() - y, bg);
    rule(0, y, view.width(), y);
    int top = y + 12, xx = 22;
    auto control = [&](int l, QString t, Action a, bool active = false, QString hint = {},
                       bool strong = false) {
        stButton({xx, top, l, 34}, t, a, active, hint, 13, strong);
        xx += l + 7;
    };
    control(81, w.busy() ? "Пауза" : "Пуск", [&w] { w.play(); }, false, "Запуск и пауза   Пробел", true);
    control(
        52, "Шаг",
        [&w] {
            w.stop();
            w.advance();
        },
        false, "Один шаг динамики   .");
    control(
        104, w.motion == chem::Workshop::Relaxing ? "Стоп" : "Минимум",
        [&w] {
            if (w.motion != chem::Workshop::Relaxing)
                w.stop();
            w.relax();
        },
        w.motion == chem::Workshop::Relaxing, "Поиск геометрии с малыми силами   M");
    control(41, "↺", [&w] { w.seek(0); }, false, "К началу опыта   Home + Ctrl");
    control(
        85, "Задать K",
        [this, &w] {
            stMenu(cursor, {"0 K  ·  остановить ядра", "100 K", "300 K", "600 K", "1000 K"},
                   [&w](int i) { w.warm(std::array{0, 100, 300, 600, 1000}[i]); });
        },
        false, "Начальные скорости по температуре");
    control(
        86, number(w.stepSize, 2) + " фс",
        [this, &w] {
            stMenu(cursor, {"0,05 фс", "0,10 фс", "0,20 фс", "0,40 фс"},
                   [&w](int i) { w.stepSize = std::array{.05, .1, .2, .4}[i]; });
        },
        false, "Длительность шага");
    control(76, "Трение", [&w] { w.friction = w.friction ? 0 : .025; }, w.friction > 0, "γ = 0,025 фс⁻¹");
    stButton(
        {r - 87, top, 87, 34}, w.graph ? "Связи" : "График", [&w] { w.graph = !w.graph; }, false,
        "Переключить наблюдение");
    rule(22, y + 58, r, y + 58);
    stTimeline = {};
    if (w.graph)
        stEnergies(y + 82, r);
    else
        stLinks(y + 81, r);
}
