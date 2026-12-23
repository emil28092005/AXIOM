#include "viewer.hpp"
#include "matter/style.hpp"
#include <QDateTime>
#include <QDir>
#include <QPainterPath>
#include <QUuid>

namespace layers {
using namespace matter;
namespace {
QString storage() {
    auto base = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return (base.isEmpty() ? QDir::homePath() : base) + "/AXIOM";
}
const QStringList stiffness{"0,05", "0,15", "0,40"};
const std::array<int, 6> angles{150, 90, 30, 210, -90, -30};
const QStringList arrows{"↖", "↑", "↗", "↙", "↓", "↘"};
} // namespace

void Viewer::Motion::sync(bool reset) {
    if (reset) {
        trace.clear();
        drift = 0;
        success(ax96_info(world.get(), &source));
        int group, deg, k;
        success(ax96_settings(world.get(), &group, &deg, &k));
        if (group) {
            layer = group;
            angle = deg;
            strength = k;
        }
    }
    const int size = ax96_length(world.get());
    for (int k = int(trace.size()); k < size; k++) {
        auto f = snapshotOf(world, k);
        trace.push_back({int(f.hcp), int(f.fcc), f.work_eV});
        drift = std::max(drift, std::abs(f.drift_eV));
    }
    index = last();
}
void Viewer::launchDrive() {
    driveEnter();
}
void Viewer::driveEnter() {
    if (driving || !timeline || active())
        return;
    if (timeline->page[Quench].empty()) {
        notify("Завершите подготовку при 9 К");
        return;
    }
    auto &run = runs[current];
    if (!run.world) {
        run.world = attach(current);
        run.sync(true);
    }
    choose(Quench);
    driving = true;
    selection = 0;
    planeIndex = -1;
    local = false;
    status.clear();
    camera.yaw = -16;
    camera.pitch = 11;
    camera.zoom = 1.03f;
    changed();
}
void Viewer::driveStart() {
    auto &m = rig();
    if (m.inFlight()) {
        running = !running;
        changed();
        return;
    }
    if (m.index != m.last()) {
        m.index = m.last();
        notify("Показано последнее состояние. Нажмите ещё раз для сдвига.");
        changed();
        return;
    }
    success(ax96_push(m.world.get(), m.layer, m.angle, m.strength));
    status.clear();
    running = true;
    changed();
}
void Viewer::driveTick() {
    if (!running)
        return;
    auto &m = rig();
    if (m.index < m.last())
        ++m.index;
    else if (m.inFlight()) {
        success(ax96_steps(m.world.get(), 1));
        m.sync();
    }
    if (m.index == m.last() && !m.inFlight())
        running = false;
    changed();
}
void Viewer::driveUndo() {
    running = false;
    auto &m = rig();
    success(ax96_undo(m.world.get()));
    m.sync(true);
    changed();
}
void Viewer::drivePlay() {
    auto &m = rig();
    if (running)
        running = false;
    else {
        if (!m.inFlight() && m.index == m.last())
            m.index = 0;
        running = true;
    }
    changed();
}
void Viewer::driveSave() {
    running = false;
    QDir().mkpath(storage());
    auto initial =
        storage() + "/Сдвиг-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".axd";
    auto file = QFileDialog::getSaveFileName(this, "Сохранить движение", initial, "AXIOM (*.axd)");
    if (file.isEmpty())
        return;
    if (!file.endsWith(".axd", Qt::CaseInsensitive))
        file += ".axd";
    success(ax96_save(rig().world.get(), file.toStdString().c_str()));
    notify("Сохранено   ·   " + file);
}
void Viewer::driveLoad() {
    running = false;
    auto file = QFileDialog::getOpenFileName(this, "Открыть движение для того же образца", storage(),
                                             "AXIOM (*.axd)");
    if (file.isEmpty())
        return;
    auto &m = rig();
    success(ax96_load(m.world.get(), file.toStdString().c_str()));
    m.sync(true);
    changed();
}
void Viewer::driveCool() {
    auto &m = rig();
    if (m.inFlight() || !m.last() || m.index != m.last()) {
        notify("Для охлаждения нужен последний кадр завершённого сдвига");
        return;
    }
    auto folder = storage() + "/Ветка_" + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss_") +
                  QUuid::createUuid().toString(QUuid::Id128).left(5);
    success(ax96_branch(m.world.get(), folder.toStdString().c_str()));
    open(folder.toStdString(), Quench);
    start({"--resume"}, folder);
}
void Viewer::driveDemo(int angle) {
    const auto src = samples() / "layers" / (angle ? "shift-" + std::to_string(angle) : "mix");
    open(src, Quench);
    driveEnter();
    if (angle && driving) {
        auto &m = rig();
        // A demo can itself become a player's editable experiment.
        // Never discard its continuation when revisiting this button.
        auto original = snapshotOf(attach(src)), last = snapshotOf(m.world);
        if (m.last() != AX96_TICKS || m.inFlight() || std::memcmp(&original, &last, sizeof(last))) {
            notify("Здесь есть ваши изменения. Продолжайте опыт или сохраните его клавишей S.");
            return;
        }
        m.angle = angle;
        m.strength = int(last.strength);
        m.layer = int(last.layer);
        m.index = 0;
        running = true;
    }
}
void Viewer::driveSeek(int x) {
    auto &m = rig();
    double part = std::clamp((x - chart.left()) / double(chart.width()), 0., 1.);
    m.index = std::min(m.last(), qRound(part * std::max(AX96_TICKS, m.last())));
    running = false;
    changed();
}
void Viewer::drivePick(QPoint p) {
    int id = lens.pick(snapshot, p - scene.topLeft());
    if (id > 0 && id / 4 <= count && !rig().inFlight()) {
        rig().layer = int(rig().source.layer[id / 4 - 1]);
        changed();
    }
}
void Viewer::driveKey(int k) {
    auto &m = rig();
    if (k == Qt::Key_Escape || k == Qt::Key_M) {
        choose(timeline->latest);
        return;
    }
    if (k == Qt::Key_Z) {
        if (m.last() || m.inFlight())
            driveUndo();
        return;
    }
    if (k == Qt::Key_S) {
        driveSave();
        return;
    }
    if (k == Qt::Key_O) {
        driveLoad();
        return;
    }
    if (k == Qt::Key_K) {
        driveCool();
        return;
    }
    if (k == Qt::Key_F) {
        camera = {};
        camera.yaw = -16;
        camera.pitch = 11;
        camera.zoom = 1.03f;
        changed();
        return;
    }
    if (k == Qt::Key_Home || k == Qt::Key_End) {
        running = false;
        m.index = k == Qt::Key_Home ? 0 : m.last();
        changed();
        return;
    }
    if (k == Qt::Key_Enter || k == Qt::Key_Return) {
        driveStart();
        return;
    }
    if (k == Qt::Key_Space) {
        if (!m.last() && !m.inFlight())
            driveStart();
        else
            drivePlay();
        return;
    }
    if (m.inFlight())
        return;
    if (k >= Qt::Key_1 && k <= Qt::Key_6)
        m.layer = k - Qt::Key_0;
    if (k == Qt::Key_Left || k == Qt::Key_Right)
        m.angle = -90 + (m.angle + 90 + (k == Qt::Key_Left ? 60 : 300)) % 360;
    if (k == Qt::Key_Up || k == Qt::Key_Down)
        m.strength = 1 + (m.strength + (k == Qt::Key_Up ? 0 : 1)) % 3;
    changed();
}

void Viewer::driveHeader() {
    auto &m = rig();
    button(
        {267, 12, 116, 35}, "Смешанная", [this] { driveDemo(0); }, "Своя попытка на смешанном образце",
        preset == 2);
    button(
        {390, 12, 98, 35}, "Запись 90°", [this] { driveDemo(90); }, "Повтор опыта при 90°",
        current.filename() == "shift-90", 13);
    button(
        {495, 12, 105, 35}, "Запись 150°", [this] { driveDemo(150); }, "Повтор опыта при 150°",
        current.filename() == "shift-150", 13);
    int end = width() - 18;
    if (end > 1150)
        text(622, 29, QString("Опыт   ·   %1").arg(m.source.seed), 13, dim, 600, end - 1050);
    button(
        {end - 421, 12, 107, 35}, "Открыть…", [this] { driveLoad(); },
        "Восстановить сдвиг для этих же частиц   [O]", false, 13);
    button(
        {end - 307, 12, 110, 35}, "Сохранить", [this] { driveSave(); }, "Сохранить все кадры в AXD   [S]",
        false, 13);
    button(
        {end - 190, 12, 190, 35}, "К образцу   ·   Esc", [this] { choose(timeline->latest); },
        "Вернуться к истории этого расчёта", true, 14);
}
void Viewer::driveScreen() {
    driveScene();
    driveTools();
    driveChart();
}
void Viewer::driveScene() {
    auto &run = rig();
    const auto f = snapshotOf(run.world, run.index);
    const auto L = vectorOf(run.source.box);
    const auto r = endpoints(f);
    const auto pattern = analyze(L, r);
    snapshot = {};
    snapshot.c.material = AX_HYDROGEN;
    snapshot.c.box = std::max({L.x, L.y, L.z});
    snapshot.m.spacing = 2.00;
    lens = camera;
    lens.color = Molecule;
    lens.chamber = false;
    lens.selected = -1;
    auto axes = [](Vec p) { return Vec{p.x, -p.z, p.y}; };
    Complex v{};
    for (auto p : r)
        v += turn(6 * p.z / L.z);
    const double offset = (std::arg(v) / (2 * pi) + 2.5) * L.z / 6;
    Vec middle{};
    for (int i = 0; i < count; i++) {
        Vec p = image(r[i] - Vec{0, 0, offset}, L);
        const auto group = int(run.source.layer[i]);
        ax_body b{};
        b.position = axes(p);
        if (group == run.layer)
            middle += p * (1. / 16.);
        int col = 2;
        if (group == run.layer)
            col = 1;
        else if (pattern.pattern != "------" && pattern.pattern[pattern.assignment[i]] == 'A')
            col = 0;
        b.id = unsigned((i + 1) * 4 + col);
        snapshot.bodies.push_back(b);
    }
    renderScene();
    int y = scene.y();
    text(22, y + 30, "Слой " + QString::number(run.layer) + "   ·   16 H₂", 19, ink, 740);
    text(22, y + 58, "Динамика центров масс", 14, dim);
    const bool playback = run.index != run.last();
    const QString label = run.index == 0         ? "До сдвига"
                          : f.elapsed_fs <= 100  ? "Захват слоя"
                          : f.elapsed_fs <= 900  ? "Движение опоры"
                          : f.elapsed_fs <= 1100 ? "Снятие нагрузки"
                          : f.elapsed_fs <= 2000 ? "Термостат 9 К"
                                                 : "Свободное движение";
    text(split - 21, y + 30, label, 15, run.index ? accent : dim, 650, 218, 2);
    if (run.index > 0)
        text(split - 21, y + 56,
             QString("Слой %1   ·   %2°%3")
                 .arg(f.layer)
                 .arg(f.angle_deg)
                 .arg(playback ? "   ·   повтор" : ""),
             13, dim, 600, 219, 2);
    // Plane coordinates are laboratory x,y. Project a displacement vector
    // using the camera so the arrow rotates with the sample.
    auto at = [&](Vec p) { return lens.project(vec(axes(p))).toPointF() + scene.topLeft(); };
    const double a = run.angle * pi / 180., length = L.x / (4 * std::sqrt(3.));
    const auto x = at(middle), target = at(middle + Vec{length * std::cos(a), length * std::sin(a), 0});
    auto delta = target - x;
    auto size = std::hypot(delta.x(), delta.y());
    if (size >= 4) {
        delta /= size;
        auto normal = QPointF(-delta.y(), delta.x());
        for (int pass = 0; pass <= 1; pass++) {
            auto color = pass ? ink : opacity(bg, 185);
            double thick = pass ? 2.4 : 5;
            line(x, target, color, thick);
            for (double sign : {-1., 1.})
                line(target, target - delta * 8 + normal * (sign * 5.), color, thick);
        }
        dot(x, 4.4, gold);
    }
    scaleBar(2.);
    int xx = split - 294;
    text(xx, bottom - 26, "Слои", 13, dim, 600);
    for (int i = 0; i < 6; i++) {
        int bx = xx + 52 + 37 * i;
        char code = f.sequence[i];
        QColor color = code == 'A' ? accent : code == 'B' ? blue : code == 'C' ? gold : soft;
        rectFill({bx, bottom - 41, 31, 30}, opacity(color, 30), opacity(color, 145), 5);
        text(bx + 16, bottom - 26, QString(QChar(code)), 15, color, 720, 28, 1);
    }
    text(22, y + 100, "ГПУ", 13, dim, 600);
    text(83, y + 100, QString::number(f.hcp), 16, accent, 700, 60, 2);
    text(22, y + 126, "ГЦК", 13, dim, 600);
    text(83, y + 126, QString::number(f.fcc), 16, gold, 700, 60, 2);
    if (run.index == run.last() && !run.inFlight() && f.time_fs && (f.hcp == 96 || f.fcc == 96)) {
        auto c = f.hcp == 96 ? accent : gold;
        rectFill({21, y + 158, 156, 56}, opacity(c, 18), opacity(c, 126), 8);
        text(36, y + 176, "96 из 96", 16, c, 730);
        text(36, y + 199, f.hcp == 96 ? "Гексагональная" : "Кубическая", 13, c, 600);
    }
    g->restore();
}
void Viewer::driveTools() {
    auto &m = rig();
    auto f = snapshotOf(m.world, m.index);
    bool busy = m.inFlight();
    const int top = scene.y();
    int x = split + 22, w = width() - split - 44;
    g->fillRect(split, top, width() - split, height() - top, panel);
    line({double(split), double(top)}, {double(split), double(height())}, border);
    int y = top + 31;
    text(x, y, "Выберите слой", 19, ink, 720, w);
    int unit = (w + 6) / 6;
    y += 24;
    for (int k = 1; k <= 6; k++)
        button({x + (k - 1) * unit, y, unit - 6, 36}, QString::number(k),
               busy ? Handler{} : Handler([this, k] {
                   rig().layer = k;
                   changed();
               }),
               "Группа из 16 исходных молекул", m.layer == k, 16, false, m.layer == k ? gold : ink);
    y += 63;
    text(x, y, "Направление в плоскости xy", 14, dim, 600, w);
    unit = (w + 6) / 3;
    y += 18;
    for (int i = 0; i < 6; i++) {
        int angle = angles[i];
        button({x + (i % 3) * unit, y + (i / 3) * 40, unit - 6, 34},
               arrows[i] + "  " + QString::number(angle) + "°", busy ? Handler{} : Handler([this, angle] {
                   rig().angle = angle;
                   changed();
               }),
               "Угол от оси x   [← →]", m.angle == angle, 15);
    }
    y += 99;
    text(x, y, "Жёсткость пружины, эВ/Å²", 14, dim, 600, w);
    y += 18;
    for (int i = 0; i < 3; i++)
        button({x + i * unit, y, unit - 6, 34}, stiffness[i], busy ? Handler{} : Handler([this, i] {
                   rig().strength = i + 1;
                   changed();
               }),
               "Управление силой   [↑ ↓]", m.strength == i + 1, 15);
    y += 49;
    QString prompt = busy                  ? (running ? "Пауза" : "Продолжить")
                     : m.index != m.last() ? "К концу записи"
                                           : "Приложить силу";
    button(
        {x, y, w - 89, 40}, prompt, [this] { driveStart(); }, "Сдвинуть опору и отпустить слой   [Enter]",
        false, 15, true);
    button({x + w - 82, y, 82, 40}, "Отмена",
           busy || m.last() ? Handler([this] { driveUndo(); }) : Handler{},
           "Отменить последнее воздействие   [Z]", false, 13);
    int dy = std::clamp((height() - 584) / 5, 26, 40);
    y += 49 + dy / 2;
    auto row = [&](QString label, QString value, QColor c = ink) {
        text(x, y, label, 14, dim, 500, int(w * .55));
        text(x + w, y, value, 15, c, 650, int(w * .45), 2);
        y += dy;
    };
    row("Температура", fmt(f.temperature_K, 2) + " K");
    row("Смещение", fmt(std::hypot(f.dx_A, f.dy_A), 3) + " Å", gold);
    row("Работа силы", fmt(f.work_eV, 5) + " эВ");
    row("Тепло в образец", fmt(f.heat_eV, 5) + " эВ");
    row("Невязка энергии", fmt(f.drift_eV * 1.e6, 2) + " мкэВ", accent);
    int z = height() - 69;
    line({double(x), z - 14.}, {double(x + w), z - 14.}, border);
    bool can = !busy && m.last() > 0 && m.index == m.last();
    button({x, z, w, 43}, "Охладить до 4,2 K   ↗", can ? Handler([this] { driveCool(); }) : Handler{},
           "Новая ветка с квантовым расчётом и своим файлом для «Эхо»   [K]", can, 15);
}
void Viewer::driveChart() {
    auto &m = rig();
    int y = bottom + 28;
    g->fillRect(0, bottom, split, height() - bottom, panel);
    line({0., double(bottom)}, {double(split), double(bottom)}, border);
    button({20, y - 16, 110, 33},
           running        ? "Пауза"
           : m.inFlight() ? "Дальше"
                          : "Повтор",
           m.last() || m.inFlight() ? Handler([this] { drivePlay(); }) : Handler{},
           "Пауза и воспроизведение   [Пробел]", running);
    text(147, y, QString::number(10 * m.index) + " фс", 15, ink, 650, 142);
    dot({275., double(y)}, 4, accent);
    text(286, y, "ГПУ", 13, dim, 600);
    dot({350., double(y)}, 4, gold);
    text(361, y, "ГЦК", 13, dim, 600);
    text(split - 21, y, "Доля молекул   ·   шаг 10 фс", 13, dim, 500, split - 424, 2);
    chart = {55, bottom + 58, split - 83, height() - bottom - 86};
    int steps = std::max(AX96_TICKS, m.last());
    auto px = [&](int k) { return chart.x() + chart.width() * double(k) / steps; };
    auto py = [&](double v) { return chart.y() + chart.height() * (1. - v); };
    for (double v : {0., .5, 1.}) {
        text(36, int(py(v)), fmt(v, int(v == .5)), 12, dim, 500, 40, 2);
        line({double(chart.x()), py(v)}, {double(chart.right()), py(v)}, border);
    }
    for (int k = 0; k < steps; k += AX96_TICKS) {
        int right = std::min(steps, k + 110);
        g->fillRect(QRectF(px(k), py(1.), px(right) - px(k), chart.height()), opacity(blue, 21));
    }
    for (int j : {1, 0}) {
        QPainterPath path;
        for (int i = 0; i <= m.last(); ++i) {
            QPointF p(px(i), py((j ? m.trace[i].cube : m.trace[i].hex) / 96.));
            if (!i)
                path.moveTo(p);
            else
                path.lineTo(p);
        }
        QColor col = j ? gold : accent;
        g->setBrush(Qt::NoBrush);
        g->setPen(QPen(col, 1.85));
        g->drawPath(path);
        dot({px(m.index), py((j ? m.trace[m.index].cube : m.trace[m.index].hex) / 96.)}, 4.4, col);
    }
    line({px(m.index), py(1) - 5}, {px(m.index), py(0) + 4}, ink, 1.2);
    if (!m.last())
        text(chart.center().x(), chart.center().y(), "Соберите все 96 молекул в ГПУ или ГЦК одним сдвигом.",
             14, dim, 550, chart.width() - 42, 1);
}
} // namespace layers
