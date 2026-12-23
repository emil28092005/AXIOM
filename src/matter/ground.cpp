#include "window.hpp"
#include "style.hpp"
#include <QFileDialog>
#include <QSaveFile>
#include <QTextStream>
#include <QStandardPaths>
#include <chrono>
#include <cmath>

namespace matter {
void Window::startGround() {
    stop();
    spinning = help = false;
    drag = None;
    if (!light() || s.domains * 2 != s.count || s.domains < 2 || c.mass != m.mass) {
        alert("Нужны от двух до четырёх пар H₂. Откройте опыт «Образование четырёх H₂».");
        return;
    }
    ground.config.molecules = s.domains;
    restartGround();
}
void Window::restartGround() {
    auto &g = ground;
    if (g.pending.valid())
        finishGround();
    Handle w = empty();
    restore(w.get(), sim.at().bytes);
    auto state = std::shared_ptr<ax_cluster>(ax_cluster_create(&g.config, w.get()), ax_cluster_destroy);
    if (!state)
        throw std::runtime_error(ax_error());
    g.run = std::move(state);
    check(ax_cluster_observe(g.run.get(), &g.e));
    g.distances = {};
    g.trace.clear();
    g.history.clear();
    g.ensemble.clear();
    g.visible = g.running = g.dirty = true;
    g.goal = 40;
    g.current = 0;
    g.points = g.rotating = false;
    notice.clear();
    update();
}
void Window::closeGround() {
    journey = 0;
    auto &g = ground;
    g.visible = g.running = g.rotating = false;
    if (g.pending.valid())
        finishGround();
    g.run.reset();
    notice.clear();
    refresh();
}
void Window::switchGround() {
    auto &g = ground;
    if (g.running) {
        g.running = false;
        finishGround();
    } else {
        if (int(g.e.measured) >= g.goal)
            g.goal += 40;
        g.running = true;
    }
    update();
}
void Window::stepGround() {
    auto &g = ground;
    if (g.pending.valid())
        return;
    g.pending = std::async(std::launch::async, [q = g.run] {
        check(ax_cluster_run(q.get(), 1));
        ax_estimate e{};
        check(ax_cluster_observe(q.get(), &e));
        return e;
    });
}
void Window::finishGround() {
    auto &g = ground;
    if (!g.pending.valid())
        return;
    uint32_t previous = g.e.snapshots;
    g.e = g.pending.get();
    g.trace.push_back(g.e);
    check(ax_cluster_distances(g.run.get(), g.distances.data(), AX_DISTANCE_BINS));
    if (g.e.snapshots != previous) {
        std::vector<ax_pose> batch(g.config.population);
        check(ax_cluster_poses(g.run.get(), batch.data(), g.config.population));
        if (g.ensemble.size() + batch.size() > 3072)
            g.ensemble.erase(g.ensemble.begin(), g.ensemble.begin() + batch.size());
        g.ensemble.insert(g.ensemble.end(), batch.begin(), batch.end());
        g.history.push_back(g.e.example);
        g.current = int(g.history.size()) - 1;
        g.dirty = true;
    } else if (!g.e.snapshots)
        g.dirty = true;
    if (int(g.e.measured) >= g.goal)
        g.running = false;
    update();
}
void Window::tickGround() {
    auto &g = ground;
    if (g.pending.valid() && g.pending.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready)
        finishGround();
    if (g.running && !g.pending.valid())
        stepGround();
}
void Window::poseGround(int delta) {
    auto &g = ground;
    if (g.running)
        switchGround();
    int n = int(g.history.size());
    if (!n)
        return;
    g.current = (g.current + delta + n) % n;
    g.points = false;
    g.dirty = true;
    update();
}
void Window::saveGround(QString path) const {
    const auto &g = ground;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        throw std::runtime_error(f.errorString().toStdString());
    QTextStream o(&f);
    o.setLocale(QLocale::c());
    o.setRealNumberPrecision(15);
    o << "molecules,population,seed,tau_invK,block,measured,energy_K,mean_K,block_sem_K,acceptance,projected,"
         "mean_distance_A";
    for (unsigned i = 0; i < g.config.molecules; i++)
        o << ",proton_a_" << i << ",proton_b_" << i;
    o << '\n';
    for (auto &e : g.trace) {
        auto &c = g.config;
        o << c.molecules << ',' << c.population << ',' << c.seed << ',' << c.tau << ',' << e.blocks << ','
          << e.measured << ',' << e.block_K << ',' << e.mean_K << ',' << e.sem_K << ',' << e.accepted << ','
          << e.snapshots << ',' << e.mean_distance;
        for (unsigned i = 0; i < 2 * c.molecules; i++)
            o << ',' << e.proton[i];
        o << '\n';
    }
    o.flush();
    if (o.status() != QTextStream::Ok || !f.commit())
        throw std::runtime_error("Не удалось сохранить CSV");
}
void Window::exportGround() {
    if (ground.running)
        switchGround();
    auto path = QFileDialog::getSaveFileName(
        this, "Энергия кластера",
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/AXIOM-DMC.csv",
        "CSV (*.csv)");
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += ".csv";
    saveGround(path);
    alert("Блоки сохранены");
}
void Window::drawGround() {
    auto &g = ground;
    auto &e = g.e;
    const auto &c = g.config;
    const int n = int(c.molecules);
    int W = width(), H = height(), L = W - side;
    int lower = H - std::clamp(H / 4, 182, 251);
    bool compact = H < 800;
    p->fillRect(0, 0, W, top, panel);
    rule(0, top - 1, W, top - 1, border);
    icon(38, 31, "atom", accent, 33);
    label(67, 30, "AXIOM", 21, ink, 750);
    rule(158, 18, 158, 43, border);
    button(
        {178, 13, 163, 36}, "←   Молекулы H₂", [this] { closeGround(); }, false,
        "Вернуться к исходному образцу   [Esc]", "ground-close");
    if (n == 4 && s.count == 8)
        button(
            {360, 13, 187, 36}, "Собрать 32 H₂   →", [this] { startSolid(true); }, false,
            "Соединить четыре пары с семью независимыми образцами. Новый расчёт при заданной плотности.",
            "solid", {}, true);
    else
        label(362, 31, "Квантовый кластер", 15, accent, 600);
    button(
        {W - 298, 13, 147, 36}, "Данные  ·  CSV", [this] { exportGround(); }, false,
        "Энергии по блокам   [Ctrl+S]", "export-ground");
    button(
        {W - 143, 13, 123, 36}, "Снимок", [this] { files(6); }, false, "Сохранить PNG   [S]", "shot",
        "camera");

    const std::array<QColor, 4> colors{accent, gold, blue, QColor("#d49dff")};
    const int count = int(g.history.size());
    const auto &pose = count ? g.history[g.current] : e.example;
    const bool cloud = g.points && count;
    QSize screen(L, lower - top);
    QSize resolution = screen * std::min(1., 3060. / std::max(screen.width(), screen.height()));
    Lens cam;
    cam.yaw = g.yaw;
    cam.pitch = g.pitch;
    cam.chamber = true;
    cam.color = Molecule;
    cam.mode = cloud ? Probability : Atoms;
    Snapshot data;
    data.c.material = AX_HYDROGEN;
    data.c.box = 9.;
    data.m.spacing = cloud ? .51 : 2.55;
    for (int i = 0; i < n && !cloud; i++)
        data.c.box = std::max(data.c.box, 2.1 * (vec(pose.centre[i]).length() + 1.35));
    if (cloud)
        data.c.box = 11.4;
    cam.pan = {0, .033};
    cam.set(screen, data);
    if (g.dirty || g.frame.size() != resolution) {
        auto append = [&](const ax_pose &pose) {
            for (int i = 0; i < n; i++) {
                ax_body b{};
                b.position = pose.centre[i];
                b.id = i;
                data.bodies.push_back(b);
            }
        };
        if (cloud)
            for (auto &a : g.ensemble)
                append(a);
        else
            append(pose);
        data.s.count = uint32_t(data.bodies.size());
        g.frame = display.draw(resolution, cam, data);
        g.dirty = false;
    }
    p->drawImage(QRect(QPoint(0, top), screen), g.frame);
    label(22, top + 29, "Кластер из " + QString::number(n) + " молекул H₂", 21, ink, 700);
    label(22, top + 56, "Параводород   ·   J = 0   ·   Сильвера — Голдман", 13, dim, 480);
    button(
        {L - 284, top + 19, 117, 34}, "Выборка",
        [this] {
            ground.points = false;
            ground.dirty = true;
        },
        !cloud, "Показать одну конфигурацию", "pose");
    button({L - 160, top + 19, 139, 34}, "Распределение",
           count ? Action([this] {
               ground.points = true;
               ground.dirty = true;
           })
                 : Action{},
           cloud, "Проекция центров молекул относительно центра масс", "ensemble");
    if (!cloud) {
        for (int i = 0; i < n; i++) {
            int y = top + 96 + 25 * i;
            dot(28, y, 4.7, colors[i]);
            label(41, y, QString("H%1   +   H%2").arg(e.proton[2 * i]).arg(e.proton[2 * i + 1]), 13, dim,
                  520);
        }
        // Each coloured sphere represents a rotationally averaged molecule.
        auto pos = [&](int i) { return cam.project(vec(pose.centre[i])).toPointF() + QPointF(0, top); };
        float rad = cam.projectedRadius(data);
        p->setPen(QPen(opacity(dim, 116), 1.2, Qt::DashLine));
        for (int i = 0; i < n; i++)
            for (int j = 0; j < i; j++) {
                auto a = pos(i), b = pos(j);
                auto d = b - a;
                double len = std::hypot(d.x(), d.y());
                if (len > 2 * rad + 10)
                    p->drawLine(a + d * ((rad + 4) / len), b - d * ((rad + 4) / len));
            }
    }
    int pixels = qRound(2 * cam.scale), base = lower - 27;
    label(22, base - 17, "2 Å", 12, ink, 550);
    rule(22, base, 22 + pixels, base, dim, 2);
    rule(22, base - 4, 22, base + 4, dim);
    rule(22 + pixels, base - 4, 22 + pixels, base + 4, dim);
    if (cloud) {
        right(L - 22, base - 7,
              QString::number(g.ensemble.size()) + " конфигураций   ·   проекция центров масс", 13, dim, 500,
              458);
    } else if (count) {
        right(L - 109, base - 9,
              "Выборка  " + QString::number(g.current + 1) + " / " + QString::number(count), 13, dim, 520);
        button(
            {L - 95, base - 24, 33, 31}, "‹", [this] { poseGround(-1); }, false, "Предыдущая   [←]",
            "prev-pose", {}, false, 21);
        button(
            {L - 54, base - 24, 33, 31}, "›", [this] { poseGround(1); }, false, "Следующая   [→]",
            "next-pose", {}, false, 21);
    } else
        right(L - 22, base - 9, "Начальные конфигурации   ·   адаптация", 13, dim, 500, 374);
    p->fillRect(0, lower, L, H - lower, panel);
    rule(0, lower, L, lower, border);
    label(22, lower + 23, "Энергия кластера,  E / kᵦ", 15, ink, 650);
    dot(L - 276, lower + 23, 4, blue);
    label(L - 263, lower + 23, "Один блок", 12, dim, 480);
    dot(L - 149, lower + 23, 4, accent);
    label(L - 136, lower + 23, "Среднее", 12, dim, 480);
    int x0 = 80, x1 = L - 24, y0 = lower + 46, y1 = H - 78;
    if (e.measured) {
        double lo = e.mean_K, hi = e.mean_K;
        for (const auto &row : g.trace)
            if (row.measured) {
                lo = std::min(lo, row.block_K);
                hi = std::max(hi, row.block_K);
            }
        lo = std::floor(lo * 2 - .25) / 2;
        hi = std::ceil(hi * 2 + .25) / 2;
        for (int i = 0; i <= 2; ++i) {
            int y = y0 + (y1 - y0) * i / 2;
            right(68, y, fmt(hi + (lo - hi) * i / 2, 2), 12, dim, 500, 64);
            rule(x0, y, x1, y, border);
        }
        for (bool mean : {false, true}) {
            QPainterPath line;
            for (auto &row : g.trace)
                if (row.measured) {
                    int x = x0 + (x1 - x0) * (row.measured - 1) / std::max(g.goal - 1, 1);
                    int y = y0 + int((hi - (mean ? row.mean_K : row.block_K)) * (y1 - y0) / (hi - lo));
                    if (row.measured == 1)
                        line.moveTo(x, y);
                    else
                        line.lineTo(x, y);
                }
            p->setPen(QPen(mean ? accent : opacity(blue, 185), mean ? 2.45 : 1.55));
            p->setBrush(Qt::NoBrush);
            p->drawPath(line);
            auto pt = line.currentPosition();
            dot(int(pt.x()), int(pt.y()), 3.5, mean ? accent : blue);
        }
    } else {
        text({0, y0, L, y1 - y0}, "Во время адаптации энергия не входит в среднее", 14, dim, 470,
             Qt::AlignCenter);
    }
    button(
        {20, H - 55, 151, 36},
        g.running                   ? "Пауза"
        : int(e.measured) >= g.goal ? "+ 40 блоков"
                                    : "Продолжить",
        [this] { switchGround(); }, false, "Приостановить или продолжить   [Пробел]", "project",
        g.running ? "pause" : "play", true);
    button(
        {178, H - 55, 147, 36}, "Новый запуск",
        [this] {
            ++ground.config.seed;
            restartGround();
        },
        false, "Повторить с другим зерном генератора", "resample", "reset");
    right(L - 22, H - 37,
          e.blocks < e.warmup ? QString("Адаптация  %1 / %2").arg(e.blocks).arg(e.warmup)
                              : QString("Измерения  %1 / %2").arg(e.measured).arg(g.goal),
          14, ink, 580);
    int x = L + 21, z = W - 21, w = z - x;
    p->fillRect(L, top, side, H - top, panel);
    rule(L, top, L, H, border);
    QRect r(x, top, w, H - top);
    int y = top + 32;
    label(x, y, "Основное состояние", 16, ink, 710);
    right(z, y, "0 K", 14, accent);
    y += 54;
    label(x, y, e.measured ? fmt(e.mean_K, 3) + " K" : "Расчёт…", 29, ink, 630);
    y += 37;
    row(r, y, "Ошибка по блокам", e.measured >= 2 ? "± " + fmt(e.sem_K, 3) + " K" : "—", dim);
    hit({x, y - 11, w, 22}, {},
        "Стандартная ошибка по блокам без поправки на корреляции и систематические эффекты");
    y += 30;
    rule(x, y, z, y, border);
    y += 29;
    row(r, y, "Зерно", QString::number(c.seed), ink);
    y += 28;
    row(r, y, "Ансамбль", QString::number(c.population), ink);
    y += 28;
    row(r, y, "Шаг", fmt(c.tau, 4) + " K⁻¹", ink);
    y += 28;
    row(r, y, "Принято ходов", e.blocks ? fmt(e.accepted * 100, 1) + " %" : "—", ink);
    y += 28;
    row(r, y, "Среднее расстояние", e.snapshots ? fmt(e.mean_distance, 3) + " Å" : "—", gold);
    y += 27;
    rule(x, y, z, y, border);
    y += 30;
    label(x, y, "Расстояния в парах", 15, ink, 650);
    int a = y + 31, b = H - (compact ? 173 : 214);
    double high = *std::max_element(g.distances.begin(), g.distances.end());
    high = std::max(high, .005);
    for (int k = 0; k <= 2; k++)
        rule(x, a + (b - a) * k / 2, z, a + (b - a) * k / 2, border);
    for (int k = 0; k < 120; k++) {
        int y1 = b - int(g.distances[k] * (b - a) / high);
        if (y1 < b)
            p->fillRect(x + w * k / 120, y1, w * (k + 1) / 120 - w * k / 120, b - y1, accent);
    }
    label(x, b + 15, "0", 12, dim, 480);
    right(z, b + 15, "12 Å", 12, dim);
    if (!e.snapshots)
        text({x, a, w, b - a}, "Копим выборку", 13, dim, 500, Qt::AlignCenter);
    if (e.snapshots && QRect(x, a, w, b - a).contains(mouse)) {
        int k = std::clamp((mouse.x() - x) * 120 / w, 0, 119);
        rule(x + w * k / 120, a, x + w * k / 120, b, ink);
        right(z, y, fmt(.1 * k, 1) + " Å   ·   " + fmt(100 * g.distances[k], 1) + " %", 12, accent, 600, 120);
    }
    rule(x, b + 39, z, b + 39, border);
    body({x, b + 56, w, H - b - 66},
         compact
             ? "Метод Монте-Карло. Ноль энергии соответствует раздельным H₂. Сферы показывают центры молекул."
             : "Диффузионный метод Монте-Карло. Ноль энергии соответствует раздельным H₂. Здесь приняты "
               "пара-состояния молекул. На экране выборки, время образца остановлено.",
         13, dim);
}
} // namespace matter
