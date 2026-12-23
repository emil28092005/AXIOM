#include "window.hpp"
#include "style.hpp"
#include <QApplication>
#include <QSettings>
#include <QFileInfo>
#include <QDir>
#include <QCloseEvent>
#include <cmath>
#include <cstdio>

namespace matter {
Window::Window(bool interactive) : live(interactive) {
    setWindowTitle("AXIOM   /   Материя");
    setMinimumSize(1060, 730);
    resize(1400, 890);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    clock.start();
    if (live)
        lessonMask = QSettings("AXIOM", "Matter").value("challenges", 0).toInt() & 31;
    if (QFileInfo::exists(Session::sample("argon")))
        sample("argon", true);
    else {
        ax_config config{};
        check(ax_defaults(AX_ARGON, AX_CRYSTAL, 384, &config));
        sim.start(config, "Кристалл аргона");
        resetView();
        alert("Папка sample/matter недоступна", true);
    }
    connect(&ticker, &QTimer::timeout, this, [this] { guarded([this] { tick(); }); });
    if (live) {
        ticker.setTimerType(Qt::PreciseTimer);
        ticker.start(16);
    }
}
void Window::shutdown() {
    ticker.stop();
    if (cancelPreparation)
        *cancelPreparation = true;
    stop();
    if (solid.visible)
        closeSolid();
    if (ground.visible)
        closeGround();
}
void Window::guarded(Action fn) {
    try {
        if (fn)
            fn();
    } catch (const std::exception &e) {
        playing = replaying = origin.playing = origin.sequence = ground.running = solid.running = false;
        drag = None;
        journey = 0;
        if (testingJourney) {
            std::fprintf(stderr, "%s\n", e.what());
            QApplication::exit(2);
        }
        alert(QString::fromUtf8(e.what()), true);
    }
}
QString Window::species(bool shortName) const {
    if (shortName) {
        if (light())
            return c.mass > 1.6 ? "D" : "H";
        return QStringList{"Ar", "H₂O", "Si"}[c.material];
    }
    return QStringList{"Аргон", "Вода", "Кремний", c.mass > 1.6 ? "Дейтерий" : "Водород"}[c.material];
}
QString Window::model() const {
    if (light())
        return (c.mass > 1.6 ? "D" : "H") + QString("  /  спиновая модель");
    if (c.material == AX_ARGON)
        return "Ar  /  Леннард-Джонс";
    if (c.material == AX_WATER)
        return (c.mass > 19 ? "Вода " + fmt(c.mass, 2) + " u" : "H₂O") + QString("  /  mW");
    return "Si  /  Стиллинджер — Вебер";
}
QString Window::units(int n) const {
    bool water = c.material == AX_WATER;
    auto list =
        water ? QStringList{"молекула", "молекулы", "молекул"} : QStringList{"атом", "атома", "атомов"};
    int v = n % 10;
    return list[n % 100 >= 11 && n % 100 <= 14 ? 2 : v == 1 ? 0 : v >= 2 && v <= 4 ? 1 : 2];
}
QString Window::phase() const {
    if (!s.count)
        return "Пусто";
    if (light())
        return QString::number(s.domains) + (c.mass > 1.6 ? " D₂" : " H₂");
    if (s.count < 12)
        return "Кластер";
    double q = double(s.ordered) / s.count, r = double(s.dense) / s.count;
    if (q > .45)
        return "Кристалл";
    if (q > .16)
        return "Частичный порядок";
    if (r < .11)
        return "Разрежено";
    if (s.second > .18 * s.count)
        return "Несколько групп";
    if (s.largest > .7 * s.count)
        return "Плотная фаза";
    return "Скопления";
}
QString Window::simtime(double t) const {
    if (t < 999.999)
        return fmt(t, t < 10 && t != 0 ? 2 : t < 100 && t != 0 ? 1 : 0) + " фс";
    if (t < 1.e6)
        return fmt(t * .001, t < 1.e4 ? 3 : t < 1.e5 ? 2 : 1) + " пс";
    return fmt(t * 1.e-6, 3) + " нс";
}
QString Window::timeStep() const {
    return fmt(c.step, light() ? 2 : 1) + " фс";
}
QString Window::toolLabel(int t) const {
    return QStringList{"Обзор", "Нагрев", "Холод", "Толчок", "Притянуть", "Оттолкнуть", "Ластик", "Добавить"}
        .at(t + 1);
}
int Window::speedTicks() const {
    return std::array<int, 5>{1, 8, 32, 96, 256}.at(speed);
}
void Window::refresh() {
    dirty = true;
    update();
}
void Window::alert(QString a, bool failure) {
    notice = a;
    toastType = failure;
    noticeTimer.restart();
    update();
}
void Window::afterStep() {
    if (game.active()) {
        game.observe(now);
        if (game.won) {
            playing = false;
            lessonMask |= 1 << game.index;
            if (live)
                QSettings("AXIOM", "Matter").setValue("challenges", lessonMask);
            alert("Выполнено   ·   " + Mission::title(game.index));
            sub = 2;
        }
    }
    if (lens.selected > 0 && selected() < 0)
        lens.selected = -1;
    refresh();
}
void Window::tick() {
    if (!isVisible() || isMinimized() || !fatal.isEmpty() || help || QApplication::activeModalWidget() ||
        QApplication::activePopupWidget())
        return;
    if (!notice.isEmpty() && noticeTimer.elapsed() > (toastType ? 4700 : 2900)) {
        notice.clear();
        update();
    }
    if (solid.visible) {
        tickSolid();
        return;
    }
    if (ground.visible) {
        tickGround();
        if (journey == 4 && int(ground.e.measured) >= ground.goal) {
            journey = 5;
            origin.pace.restart();
            if (testingJourney) {
                auto &e = ground.e;
                bool ok = origin.gas.atoms == 8 && origin.gas.emitted == 8 && s.domains == 4 &&
                          s.steps == 20750 && c.tau == 0 && !ground.running && e.snapshots > 0 &&
                          std::abs(e.mean_K + 27.59) < .4;
                std::fprintf(stderr, "Journey: 8p+8e -> %u H + %llu photons -> %u H2, %.1f fs, E/kB=%.6f K\n",
                             origin.gas.atoms, (unsigned long long)origin.gas.emitted, s.domains, s.time,
                             e.mean_K);
                if (!ok) {
                    QApplication::exit(1);
                    return;
                }
            }
        }
        if (journey == 5) {
            if (origin.pace.elapsed() > 1450 && !ground.points) {
                ground.dirty = ground.points = true;
                update();
            }
            if (origin.pace.elapsed() > 3500 &&
                (!preparation.valid() ||
                 preparation.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready)) {
                startSolid(true);
                journey = 6;
            }
        }
        return;
    }
    if (origin.visible) {
        if (journey == 1 && origin.gas.atoms == 8 && origin.pace.elapsed() >= 1800) {
            confine();
            return;
        }
        if (origin.playing && origin.pace.elapsed() >= 760)
            stepOrigin();
        auto age = origin.pace.elapsed();
        if (age < 820)
            update();
        return;
    }
    if (journey == 3 && origin.pace.elapsed() >= 2100) {
        journey = 0;
        if (s.domains == 4) {
            startGround();
            journey = 4;
        } else if (testingJourney)
            QApplication::exit(2);
        return;
    }
    if (sim.ready()) {
        sim.finish();
        afterStep();
    }
    if (playing && !sim.busy()) {
        int goal = speedTicks();
        if (game.active())
            goal = std::min(goal, light() ? 50 : 100);
        int budget = std::max(1, int((speed == 4 ? 31. : 15.) / std::max(sim.msPerStep, .001)));
        if (origin.sequence) {
            if (s.steps == 15500 && c.tau > 0) {
                sim.bath(300, 0);
                alert("Термостат отключён. Проверяем устойчивость пар.");
            }
            if (s.steps >= 20750) {
                playing = origin.sequence = false;
                if (journey == 2) {
                    journey = 3;
                    origin.pace.restart();
                }
                alert("Конец опыта    ·    " + QString::number(s.domains) + " H₂    /    210 фс в изоляции");
                refresh();
                return;
            }
            goal = std::min(goal, int((s.steps < 15500 ? 15500 : 20750) - s.steps));
        }
        sim.request(std::min(goal, budget));
    }
    if (replaying && clock.elapsed() >= 32) {
        clock.restart();
        int skip = std::array<int, 5>{1, 1, 1, 2, 4}.at(speed);
        sim.seek(std::min(sim.size() - 1, sim.film.index + skip));
        if (sim.film.index + 1 >= sim.size())
            replaying = false;
        if (autoFocus && sim.now.s.count > 0 && !light()) {
            Lens target = lens;
            target.fit(now, .67);
            if (s.dense < s.count * .45) {
                target.center = {};
                target.zoom = 1.;
            }
            lens.zoom += .11f * (target.zoom - lens.zoom);
            lens.center += .11f * (target.center - lens.center);
        }
        refresh();
    }
    if (spinning && drag == None) {
        lens.yaw = std::remainder(lens.yaw + .235f, 360.f);
        refresh();
    }
}
void Window::beginLive() {
    if (!s.count) {
        alert("Добавьте частицы инструментом «Ещё»");
        return;
    }
    if (sim.film.index + 1 < sim.size() && !game.active())
        alert("Продолжается новая ветка. B вернёт исходную.");
    if (game.won)
        clearGame();
    if (journey == 3)
        journey = 0;
    playing = true;
    replaying = false;
    refresh();
}
void Window::pause() {
    playing = replaying = false;
    if (sim.busy()) {
        sim.finish();
        afterStep();
    }
    refresh();
}
void Window::stop() {
    journey = 0;
    playing = replaying = origin.sequence = origin.playing = false;
    if (sim.busy()) {
        sim.finish();
        afterStep();
    }
    refresh();
}
void Window::one() {
    stop();
    if (!s.count)
        return;
    sim.step(1);
    afterStep();
}
void Window::seek(int i) {
    if (game.active())
        return;
    stop();
    sim.seek(i);
    refresh();
}
void Window::replay() {
    if (game.active())
        return;
    if (replaying) {
        stop();
        return;
    }
    stop();
    if (sim.size() < 2) {
        alert("Сначала запустите расчёт");
        return;
    }
    sim.seek(0);
    if (autoFocus) {
        lens.center = {};
        lens.zoom = 1;
        lens.pan = {};
    }
    lens.selected = -1;
    replaying = true;
    clock.restart();
    refresh();
}
void Window::reset() {
    stop();
    if (game.index >= 0) {
        gameStart(game.index);
        return;
    }
    sim.seek(0);
    resetView(false);
}
void Window::focus() {
    spinning = false;
    if (autoFocus) {
        lens.zoom = 1;
        lens.center = {};
        lens.pan = {};
        autoFocus = false;
    } else {
        lens.fit(now);
        autoFocus = true;
    }
    refresh();
}
void Window::fitAndFocus(bool on) {
    autoFocus = on;
    lens.zoom = 1;
    lens.center = {};
    lens.pan = {};
    if (on)
        lens.fit(now, .685f);
}
void Window::resetView(bool fit) {
    lens = Lens{};
    spinning = false;
    lens.color = c.material == AX_ARGON ? Order : Element;
    lens.mode = light() || c.material == AX_SILICON ? Contacts : Atoms;
    if (c.material == AX_WATER && fit)
        lens.mode = Surface;
    if (c.material == AX_ARGON) {
        lens.yaw = 32;
        lens.pitch = 19;
    }
    if (light()) {
        lens.yaw = 17;
        lens.pitch = 26;
    }
    if (c.material == AX_SILICON) {
        lens.yaw = 14;
        lens.pitch = 25;
    }
    fitAndFocus(fit && !light() && c.layout != AX_BULK);
    if (c.layout == AX_BULK) {
        lens.zoom = .77f;
        lens.pan = {0, .018};
    }
    if (light())
        lens.zoom = .95f;
    showTags = light();
    showVelocity = false;
    showAxes = true;
    bathTau = c.tau > 0 ? c.tau : (light() ? 7. : 65 * c.step);
    tool = -1;
    depth = 0;
    radius = light() ? 1.4 : 2.3;
    strength = .55;
    chart = light() ? 2 : 0;
    sub = 0;
    drag = None;
    speed = 2;
    layout();
    refresh();
}
void Window::sample(QString key, bool initial) {
    stop();
    sim.openSample(key);
    clearGame();
    resetView(key != "merge");
    if (key == "transfer")
        readView();
    if (key == "merge") {
        lens.mode = Surface;
        lens.zoom = 1.09f;
    }
    if (!initial && sim.film.index + 1 < sim.size())
        alert("Нажмите «Повтор», чтобы увидеть весь опыт");
}
void Window::open(QString path) {
    stop();
    if (QFileInfo(path).suffix().toLower() == "axq") {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly) || f.size() > 604 + 768 * AX_MAX_BEADS)
            throw std::runtime_error("Не удалось прочитать квантовый образец");
        newSolidPoint(f.readAll());
        QDir dir = QFileInfo(path).dir();
        const auto &s = solid.trace.front().state;
        solid.labels = recoverSources(dir.filePath("feed"), s, solid.sources) ||
                       recoverSources(dir.filePath("../origin/feed"), s, solid.sources);
        return;
    }
    sim.load(path);
    clearGame();
    resetView(s.count && s.dense > .45 * s.count);
    readView();
    refresh();
}
void Window::openBond(const QString &path, int index, const QString &shot) {
    if (QFileInfo(path).suffix().toLower() != "axq" || index < 1 || index > 32)
        throw std::runtime_error("Укажите файл AXQ и номер молекулы от 1 до 32");
    open(path);
    enterBond(index);
    if (!shot.isEmpty()) {
        if (!solid.labels)
            throw std::runtime_error("Не найдена история ячеек");
        saveScreenshot(shot);
    }
}
void Window::fromWater(double mass, QString source) {
    stop();
    ax_config config{};
    check(ax_defaults(AX_WATER, AX_CLOUD, 256, &config));
    config.seed = 73;
    config.mass = mass;
    config.box *= .72;
    config.temperature = 750;
    sim.start(config, "Из мастерской · " + source);
    sim.bath(305, 300);
    clearGame();
    resetView(false);
    lens.mode = Surface;
    speed = 3;
    alert("256 копий молекулы. В mW каждая представлена одной частицей.");
    refresh();
}
void Window::fromHydrogen(double mass) {
    stop();
    ax_config config{};
    check(ax_defaults(AX_HYDROGEN, AX_CLOUD, 8, &config));
    config.mass = mass;
    config.box *= .88;
    config.temperature = 410;
    sim.start(config, "Из лаборатории · 8 атомов");
    sim.bath(300, 7);
    clearGame();
    resetView(false);
    alert("8 отдельных атомов. Связи определяются в ходе расчёта.");
}
void Window::hydrogenSites(double mass, const std::vector<ax_body> &points) {
    if (points.empty() || points.size() > AX_MAX_H)
        throw std::runtime_error("Доступно от 1 до 8 атомов водорода.");
    stop();
    ax_config c{};
    check(ax_defaults(AX_HYDROGEN, AX_EMPTY, points.size(), &c));
    c.mass = mass;
    c.tau = 0;
    for (auto &b : points)
        c.box = std::max(c.box, double(vec(b.position).length()) * 2. + 3.);
    auto w = make(c);
    check(ax_replace(w.get(), points.data(), points.size()));
    sim.import(save(w.get()), "Водород из лаборатории");
    clearGame();
    resetView(false);
    alert("Координаты перенесены   ·   Изоляция");
}
void Window::applyCluster(const std::vector<ax_body> &patch) {
    stop();
    sim.updateSites(patch);
    afterStep();
    alert("Обновлено молекул   ·   " + QString::number(patch.size()) + "     /     Время бокса сохранено");
}
void Window::clearGame() {
    game = {};
    update();
}
void Window::showMission(int id, bool start) {
    setTab(2);
    if (start)
        gameStart(id);
}
void Window::gameStart(int id) {
    stop();
    game.begin(id, sim);
    resetView(id == 2 || id == 4);
    if (id == 2)
        lens.mode = Atoms;
    if (id == 3)
        lens.mode = Contacts;
    if (id > 1)
        lens.color = Order;
    sub = 2;
    speed = id == 4 ? 4 : id == 1 ? 3 : 2;
    chart = id == 0 || id == 2 || id == 4 ? 2 : id == 1 ? 3 : 0;
    notice.clear();
    refresh();
}
void Window::compare() {
    if (!sim.previous || game.active())
        return;
    stop();
    sim.swap();
    clearGame();
    resetView(s.dense > s.count * .6);
    alert("Другая ветка   ·   B переключает обратно");
}
void Window::setTarget(double t) {
    if (replaying || origin.sequence)
        stop();
    sim.bath(std::clamp(t, 0., m.maximum), std::max(c.step, bathTau));
    afterStep();
}
void Window::setIsolated(bool isolated) {
    if (replaying || origin.sequence)
        stop();
    sim.bath(c.temperature, isolated ? 0 : bathTau);
    afterStep();
}
void Window::setTab(int id) {
    sub = id;
    update();
}
void Window::changeMode(int id) {
    lens.mode = id;
    refresh();
}
void Window::setTool(int id) {
    if (game.active() && id != -1) {
        alert("В задаче доступны термостат и камера");
        return;
    }
    tool = id;
    if (tool != -1 && (replaying || origin.sequence))
        stop();
    update();
}
void Window::resizeBox(double factor) {
    stop();
    sim.box(c.box * factor, c.boundary, true);
    lens.center *= float(factor);
    refresh();
}
void Window::jump(int page) {
    stop();
    if (laboratory)
        laboratory(page);
}
int Window::selected() const {
    if (lens.selected > 0)
        for (size_t i = 0; i < now.bodies.size(); i++)
            if (int(now.bodies[i].id) == lens.selected)
                return int(i);
    return -1;
}
void Window::mark(int id) {
    lens.selected = id;
    if (id > 0 && !game.active())
        sub = 0;
    refresh();
}
void Window::toggleHelp() {
    stop();
    spinning = false;
    help = !help;
    drag = None;
    refresh();
}
void Window::toggleSlice() {
    lens.cut = lens.cut < .999f ? 1.f : 0.f;
    refresh();
}
void Window::closeEvent(QCloseEvent *event) {
    guarded([this] { shutdown(); });
    QWidget::closeEvent(event);
}
void Window::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    layout();
    refresh();
}
} // namespace matter
