#include "window.hpp"
#include "style.hpp"
#include <QFileDialog>
#include <QCoreApplication>
#include <cstdio>
#include <QSaveFile>
#include <QTextStream>
#include <QLocale>
#include <QStandardPaths>
#include <cmath>

namespace matter {
void Window::startJourney(bool checkRun) {
    testingJourney = checkRun;
    prepareCells();
    startOrigin();
    origin.light = {10000, 1.e11, 18, 0};
    origin.seed = 31;
    ground.config = {4, 384, 971, .0004};
    resetOrigin();
    journey = 1;
    origin.playing = true;
    if (checkRun)
        QTimer::singleShot(180000, this, [] {
            std::fprintf(stderr, "Journey timed out\n");
            QCoreApplication::exit(2);
        });
}
void Window::startOrigin() {
    stop();
    help = spinning = false;
    drag = None;
    if (!origin.gas.total)
        resetOrigin();
    origin.visible = true;
    notice.clear();
    update();
}
void Window::resetOrigin() {
    journey = 0;
    origin.playing = false;
    check(ax_plasma_begin(&origin.gas, 8, origin.seed));
    check(ax_plasma_rates(&origin.gas, &origin.light, &origin.rates));
    origin.log.clear();
    origin.pace.start();
    notice.clear();
    update();
}
void Window::closeOrigin() {
    journey = 0;
    origin.visible = origin.playing = false;
    notice.clear();
    refresh();
}
void Window::flashOrigin() {
    auto &o = origin;
    if (o.rates.captures_s + o.rates.ionizations_s <= 0) {
        alert("Все атомы нейтральны. Перенесите их в ячейку или включите УФ.");
        return;
    }
    o.playing = !o.playing;
    if (o.playing)
        stepOrigin();
    update();
}
void Window::stepOrigin() {
    auto &o = origin;
    if (o.log.size() >= 50000) {
        o.playing = false;
        alert("Журнал заполнен. Сохраните CSV и начните заново.", true);
        return;
    }
    ax_transition t{};
    auto rc = ax_plasma_event(&o.gas, &o.light, &t);
    if (rc == AX_IDLE) {
        o.playing = false;
        return;
    }
    check(rc);
    o.log.push_back({t, o.light, o.gas.time_s});
    check(ax_plasma_rates(&o.gas, &o.light, &o.rates));
    if (o.gas.atoms == o.gas.total)
        o.playing = false;
    o.pace.restart();
    update();
}
void Window::saveOrigin(const QString &path) const {
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        throw std::runtime_error(f.errorString().toStdString());
    QTextStream out(&f);
    out.setLocale(QLocale::c());
    out.setRealNumberPrecision(17);
    out << "seed,event,time_s,waiting_s,type,proton_id,electron_id,photon_eV,wavelength_nm,relative_eV,"
           "temperature_K,density_cm3,source_eV,flux_cm2_s,neutral\n";
    int n = 0, atoms = 0;
    for (const auto &[t, l, at] : origin.log) {
        atoms += t.emission ? 1 : -1;
        out << origin.seed << ',' << ++n << ',' << at << ',' << t.wait_s << ','
            << (t.emission ? "emit" : "absorb") << ',' << t.proton << ',' << t.electron << ',' << t.photon_eV
            << ',' << t.wavelength_nm << ',' << t.kinetic_eV << ',' << l.temperature << ',' << l.density_cm3
            << ',' << l.energy_eV << ',' << l.flux_cm2_s << ',' << atoms << '\n';
    }
    out.flush();
    if (out.status() != QTextStream::Ok || !f.commit())
        throw std::runtime_error("Не удалось сохранить журнал");
}
void Window::exportOrigin() {
    origin.playing = false;
    auto path = QFileDialog::getSaveFileName(
        this, "Журнал переходов",
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/AXIOM-H.csv", "CSV (*.csv)");
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += ".csv";
    saveOrigin(path);
    alert("Журнал сохранён");
}
void Window::confine() {
    auto &o = origin;
    bool automatic = journey == 1;
    stop();
    ax_config config{};
    check(ax_defaults(AX_HYDROGEN, AX_CLOUD, o.gas.total, &config));
    config.temperature = 410;
    config.box *= .88;
    Handle w(ax_confine(&o.gas, &config), ax_destroy);
    if (!w)
        throw std::runtime_error(ax_error());
    sim.import(save(w.get()), "Водород после захвата");
    sim.bath(300, 7);
    clearGame();
    closeOrigin();
    resetView(false);
    journey = automatic ? 2 : 0;
    origin.sequence = true;
    playing = true;
    speed = 3;
    alert("Новая ячейка   ·   620 фс охлаждения, затем 210 фс в изоляции");
}
void Window::drawOrigin() {
    auto &o = origin;
    auto &g = o.gas;
    auto &l = o.light;
    auto &r = o.rates;
    auto &log = o.log;
    bool complete = g.atoms == g.total;
    auto change = [this] {
        journey = 0;
        check(ax_plasma_rates(&origin.gas, &origin.light, &origin.rates));
        notice.clear();
        update();
    };
    int W = width(), H = height(), L = W - side;
    const bool tight = H < 800;
    p->fillRect(0, 0, W, top, panel);
    rule(0, top - 1, W, top - 1, border);
    icon(38, 31, "atom", accent, 33);
    label(67, 30, "AXIOM", 21, ink, 750);
    rule(158, 18, 158, 43, border);
    button(
        {178, 13, 103, 36}, "Материя", [this] { closeOrigin(); }, false, "Вернуться к текущей сцене   [Esc]",
        "back");
    button(
        {288, 13, 139, 36}, "Лаборатория",
        [this] {
            closeOrigin();
            jump(1);
        },
        false, "Рассмотреть 1s в лаборатории", "lab");
    button(
        {434, 13, 116, 36}, "p⁺  +  e⁻   →   H", [this] { startOrigin(); }, true, "Атомы водорода", "origin");
    button(
        {557, 13, 137, 36}, journey ? "Авто  ·  1 / 4" : "Весь опыт",
        [this] {
            if (journey)
                journey = 0;
            else
                startJourney();
        },
        journey, "От протонов и электронов до образца из 32 H₂. Стандартные условия, запуск с начала.",
        "journey", "replay");
    button(
        {W - 298, 13, 147, 36}, "Журнал   ·   CSV", [this] { exportOrigin(); }, false,
        "Энергии, времена и номера частиц   [Ctrl+S]", "export-origin");
    button(
        {W - 143, 13, 123, 36}, "Снимок", [this] { files(6); }, false, "Сохранить PNG   [S]", "shot",
        "camera");
    int y0 = top + 72;
    int timeline = H - (tight ? 189 : 220);
    int h = timeline - y0 - 35;
    int dx = (L - 42) / 4, dy = h / 2, x0 = (L - 3 * dx) / 2;
    uint32_t mask = 0;
    std::vector<Ball> sites;
    for (unsigned i = 0; i < 8; i++) {
        if (g.occupant[i])
            mask |= 1u << i;
        sites.push_back(
            {float(x0 + dx * (i % 4)), float(dy * (i / 4) + .43 * dy), 0, 1, 0, 0, 0, float(g.occupant[i])});
    }
    const QSize screen(L, h);
    const double factor = std::min(1., 3060. / std::max(L, h));
    const QSize resolution = screen * factor;
    if (o.mask != mask || o.cells.size() != resolution) {
        std::vector<float> grid(32);
        grid[20] = grid[14] = 1;
        auto scaled = sites;
        for (auto &site : scaled) {
            site.x *= factor;
            site.y *= factor;
        }
        o.cells = display.gpu
                      .draw({resolution.width(), resolution.height(), 8, 0,
                             float(std::min(dx, dy) * factor) * .136f, 0, 0, 0},
                            scaled, &grid)
                      .copy();
        o.mask = mask;
    }
    p->drawImage(QRect(QPoint(0, y0), screen), o.cells);
    label(22, top + 24, "Рождение водорода", 21, ink, 700);
    label(22, top + 51, "Захват в состояние 1s   ·   p⁺ + e⁻  ⇄  H + γ", 14, dim, 500);
    right(L - 22, top + 25, QString::number(g.atoms) + "  /  8 H", 21, accent, 650);
    right(L - 22, top + 51,
          QString::number(8 - g.atoms) + " p⁺    ·    " + QString::number(8 - g.atoms) + " e⁻  свободны", 13,
          dim);
    for (int i = 0; i < 8; i++) {
        auto &b = sites[i];
        int x = int(b.x), y = y0 + int(b.y);
        bool bound = g.occupant[i] > 0;
        auto col = bound ? accent : rose;
        auto e = QString::number(g.occupant[i]);
        int pos = y0 + (1 + i / 4) * dy - 22;
        QString id = "p⁺ " + QString::number(i + 1) + (bound ? "    ·    e⁻ " + e : "");
        text({x - dx / 2, pos - 12, dx, 25}, id, 14, col, 600, Qt::AlignCenter);
        if (!bound) {
            dot(x + 22, y - 24, 5.5, blue);
            rule(x + 20, y - 24, x + 24, y - 24, bg, 1.3);
            rule(x - 3, y, x + 3, y, ink, 1.6);
            rule(x, y - 3, x, y + 3, ink, 1.6);
        }
        if (!log.empty() && int(log.back().photon.proton) == i + 1) {
            auto &t = log.back().photon;
            double v = std::min(1., (o.frameElapsed >= 0 ? o.frameElapsed : o.pace.elapsed()) / 660.);
            const int a = std::min(dx, dy);
            p->setPen(QPen(opacity(t.emission ? gold : blue, 70 + int(140 * (1 - v))), 1.3));
            p->setBrush(Qt::NoBrush);
            double radius = a * (.24 + .084 * v);
            p->drawEllipse(QPointF(x, y), radius, radius);
            QPainterPath wave;
            double phase = t.emission ? v : 1 - v;
            for (int j = 0; j <= 60; ++j) {
                double d = a * (.09 + .13 * phase) + a * .0035 * j;
                QPointF q(x + d, y - .63 * d + 3.6 * std::sin(.36 * j + phase * 6.28));
                if (j)
                    wave.lineTo(q);
                else
                    wave.moveTo(q);
            }
            p->setPen(QPen(t.emission ? gold : blue, 1.85));
            p->drawPath(wave);
        }
    }
    label(22, timeline - 18, "Схема состояний   ·   срез плотности 1s   ·   размер ядра увеличен", 12, soft,
          500, L - 44);
    p->fillRect(0, timeline, L, H - timeline, panel);
    rule(0, timeline, L, timeline, border);
    label(22, timeline + 25, "Энергия фотонов", 15, ink, 650);
    QString last = "Пока нет событий";
    QColor eventColor = dim;
    if (!log.empty()) {
        auto &t = log.back().photon;
        eventColor = t.emission ? gold : blue;
        last = QString(t.emission ? "Испущен" : "Поглощён") + "   ·   " + fmt(t.photon_eV, 3) + " эВ   ·   " +
               fmt(t.wavelength_nm, 2) + " нм";
    }
    right(L - 22, timeline + 25, last, 14, eventColor, 600, 380);
    int floor = H - 78, high = timeline + 44;
    int offset = std::max(0, int(log.size()) - 24);
    double max = 16;
    for (int i = offset; i < int(log.size()); i++)
        max = std::max(max, std::ceil(log[i].photon.photon_eV + .1));
    for (int j : {0, 1}) {
        int y = j ? high : floor;
        right(70, y, j ? fmt(max, 1) : "13,598", 12, dim, 500, 60);
        rule(82, y, L - 24, y, border);
    }
    if (log.empty()) {
        text({90, high, L - 116, floor - high}, "Запустите опыт. Каждый столбик соответствует одному фотону.",
             13, dim, 450, Qt::AlignCenter);
    } else {
        double pitch = (L - 131.) / std::max(int(log.size()) - offset - 1, 8);
        for (int i = offset; i < int(log.size()); i++) {
            auto &t = log[i].photon;
            int x = 96 + int(pitch * (i - offset));
            int y = floor - int((floor - high) * (t.photon_eV - 13.59843460) / (max - 13.59843460));
            auto c = t.emission ? gold : blue;
            rule(x, y, x, floor, opacity(c, 180), 2);
            dot(x, y, 4.4, c);
            hit({x - 10, high - 7, 20, floor - high + 14}, {},
                "№ " + QString::number(i + 1) + "   ·   " + fmt(t.photon_eV, 4) + " эВ   ·   " +
                    fmt(t.wavelength_nm, 2) + " нм");
        }
    }
    bool ready = r.captures_s + r.ionizations_s > 0;
    button({20, H - 54, 110, 36}, o.playing ? "Пауза" : "Пуск",
           ready ? Action([this] { flashOrigin(); }) : Action{}, false,
           "Показать события по очереди   [Пробел]", "start-origin", o.playing ? "pause" : "play",
           ready && !complete);
    button({137, H - 54, 116, 36}, "Событие",
           ready ? Action([this] {
               origin.playing = false;
               stepOrigin();
           })
                 : Action{},
           false, "Следующий переход   [→]", "event", "next");
    button(
        {260, H - 54, 40, 36}, "", [this] { resetOrigin(); }, false, "Повторить с тем же зерном   [Home]",
        "restart-origin", "reset");
    label(317, H - 36, "t   " + fmt(g.time_s, 2) + " с", 15, ink, 600, L - 560);
    button({L - 228, H - 54, 208, 36}, "В ячейку H₂   →", complete ? Action([this] { confine(); }) : Action{},
           false, "Перенести 8 нейтральных атомов в охлаждаемую ячейку   [Enter]", "confine", {}, complete,
           14);
    int x = L + 21, end = W - 21, w = end - x;
    QRect area(x, top, w, H - top);
    p->fillRect(L, top, side, H - top, panel);
    rule(L, top, L, H, border);
    int y = top + 29;
    label(x, y, "Электронный газ", 16, ink, 700);
    right(end, y, "10¹¹ см⁻³", 14, dim);
    y += 35;
    row(area, y, "Температура", fmt(l.temperature, 0) + " K", accent);
    y += 21;
    int step = (w + 6) / 3;
    for (int i = 0; i < 3; i++) {
        int temp = 5000 * (1 << i);
        button(
            {x + i * step, y, step - 6, 32}, QString::number(temp) + " K",
            [this, temp, change] {
                origin.light.temperature = temp;
                change();
            },
            l.temperature == temp, "Температура свободных электронов");
    }
    y += 57;
    row(area, y, "Захват в 1s", fmt(r.alpha_cm3_s * 1.e13, 4) + " × 10⁻¹³", ink);
    hit({x, y - 12, w, 24}, {}, "Коэффициент рекомбинации в см³/с");
    y += 27;
    row(area, y, "Темп захвата", fmt(r.captures_s, 5) + " с⁻¹", ink);
    y += 26;
    rule(x, y, end, y, border);
    y += 31;
    label(x, y, "Ультрафиолет", 16, ink, 700);
    button(
        {end - 99, y - 16, 99, 32}, l.flux_cm2_s ? "Включён" : "Выкл.",
        [this, change] {
            auto &l = origin.light;
            l.flux_cm2_s = l.flux_cm2_s ? 0. : 5e18;
            change();
        },
        l.flux_cm2_s > 0, "Входящий поток 5 × 10¹⁸ фотонов на см² в секунду", "uv");
    y += 40;
    row(area, y, "Порог 1s", "13,5984 эВ", dim);
    y += 21;
    for (int i = 0; i < 3; i++) {
        double energy = std::array<double, 3>{13.59, 14., 18.}.at(i);
        button(
            {x + i * step, y, step - 6, 32}, fmt(energy, i ? 0 : 2) + " эВ",
            [this, energy, change] {
                origin.light.energy_eV = energy;
                change();
            },
            energy == l.energy_eV, "Энергия входящего фотона", "source" + QString::number(i));
    }
    y += 57;
    row(area, y, "Темп ионизации", fmt(r.ionizations_s, 4) + " с⁻¹", l.flux_cm2_s ? blue : ink);
    y += 28;
    rule(x, y, end, y, border);
    y += 29;
    label(x, y, "Баланс излучения", 16, ink, 700);
    y += 34;
    row(area, y, "Испущено", QString::number(g.emitted), gold);
    y += 26;
    row(area, y, "Поглощено", QString::number(g.absorbed), blue);
    y += 26;
    row(area, y, "Энергия нетто", fmt(g.radiated_eV, 3) + " эВ", ink);
    y += 26;
    row(area, y, "Из газа", fmt(g.kinetic_draw_eV, 3) + " эВ", ink);
    y += 26;
    row(area, y, "Связывание", fmt(g.atoms * 13.59843460, 3) + " эВ", accent);
    y += 23;
    if (H - y > 110) {
        rule(x, y, end, y, border);
        body({x, y + 16, w, H - y - 69},
             complete ? "Для H₂ задаём новые координаты и скорости. Номера ядер сохраняются. Ячейка "
                        "охлаждается до 300 K."
                      : "Время до события случайно. На экране интервалы одинаковы. УФ выше порога может "
                        "снова разделить атом.",
             13, dim);
    }
    button(
        {x, H - 54, w, 36}, "Другой запуск    ·    " + QString::number(o.seed),
        [this] {
            origin.seed = (origin.seed + 1) % 1000000;
            resetOrigin();
        },
        false, "Сменить зерно генератора и начать заново", "seed", "replay");
}
} // namespace matter
