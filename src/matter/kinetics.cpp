#include "kinetics.hpp"
#include "style.hpp"
#include "experiment.hpp"
#include <QDateTime>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainterPath>
#include <QSaveFile>
#include <QToolTip>
#include <QWheelEvent>
#include <cstdio>

namespace matter {
namespace {
constexpr int capacity = 520;
constexpr double minimum = 9.85, maximum = 16.95;
double balance(const ax_motion_frame &s) {
    return s.kinetic + s.potential - s.work - s.heat;
}
} // namespace
Kinetics::Kinetics(const QString &input, bool live) {
    setWindowTitle("AXIOM   /   Движение H₂");
    setMinimumSize(1060, 730);
    resize(1400, 890);
    setMouseTracking(true);
    readFile(input);
    connect(&clock, &QTimer::timeout, this, [this] {
        if (running)
            handle([this] { advance(); });
    });
    if (live)
        clock.start(display.gpu.software ? 64 : 32);
}
Kinetics::Step Kinetics::save() const {
    Step result{};
    result.bytes.resize(qsizetype(ax_motion_save_size(system.get())));
    check(ax_motion_save(system.get(), result.bytes.data(), size_t(result.bytes.size())));
    check(ax_motion_read(system.get(), &result.state));
    result.bath = bath;
    result.goal = goal;
    return result;
}
void Kinetics::readFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 604 + 768 * AX_MAX_BEADS)
        throw std::runtime_error("Не удалось прочитать состояние AXK или AXQ");
    auto bytes = f.readAll();
    uint64_t rng = 975;
    Motion next(nullptr, ax_motion_destroy);
    if (bytes.startsWith("AXKH0001"))
        next.reset(ax_motion_load(bytes.constData(), size_t(bytes.size())));
    else {
        Path q(ax_cryo_load(bytes.constData(), size_t(bytes.size())), ax_cryo_destroy);
        if (!q)
            throw std::runtime_error(ax_error());
        ax_cryo_config cfg{};
        check(ax_cryo_configuration(q.get(), &cfg));
        rng = cfg.seed;
        next.reset(ax_motion_launch(q.get(), cfg.temperature, rng));
    }
    if (!next)
        throw std::runtime_error(ax_error());
    ax_motion_frame state{};
    check(ax_motion_read(next.get(), &state));
    goal = state.box;
    bath = 0;
    seed = rng;
    fileName = QFileInfo(path).fileName();
    system = std::move(next);
    start = save();
    reset();
}
void Kinetics::restore(const Step &frame) {
    Motion next(ax_motion_load(frame.bytes.constData(), size_t(frame.bytes.size())), ax_motion_destroy);
    if (!next)
        throw std::runtime_error(ax_error());
    system = std::move(next);
    bath = frame.bath;
    goal = frame.goal;
    picture = {};
}
void Kinetics::reset() {
    restore(start);
    history = {start};
    index = 0;
    pick = 1;
    running = false;
    stride = 1;
    cam = Lens{};
    update();
}
void Kinetics::seek(int target) {
    running = false;
    int point = std::clamp(target, 0, int(history.size()) - 1);
    restore(history[point]);
    index = point;
    update();
}
void Kinetics::append() {
    auto next = save();
    history.resize(size_t(index + 1));
    history.push_back(std::move(next));
    if (history.size() > capacity)
        history.pop_front();
    index = int(history.size()) - 1;
    picture = {};
}
void Kinetics::advance() {
    try {
        for (int i = 0; i < stride; ++i) {
            // The acceleration multiplier changes frames per paint, never dt.
            double L = sample().box;
            if (std::abs(goal - L) > 1.e-10)
                check(ax_motion_box(system.get(), L + std::clamp(goal - L, -.0125, .0125)));
            check(ax_motion_run(system.get(), 24, .25, bath, bath > 0 ? 60 : 0));
            append();
        }
    } catch (...) {
        restore(history[index]);
        throw;
    }
}
void Kinetics::throttle(double t) {
    bath = t;
    running = true;
}
void Kinetics::volume(double t) {
    goal = std::clamp(t, minimum, maximum);
    running = true;
}
void Kinetics::kick(QPointF d) {
    if (!pick)
        return;
    if (QLineF({}, d).length() < 4)
        d = {78, -28};
    auto v = lens.rotation.conjugated().rotatedVector({float(d.x()), float(-d.y()), 0});
    v *= float(.025 / std::max(double(v.length()), 125.));
    check(ax_motion_kick(system.get(), uint32_t(pick), vec(v)));
    append();
    running = true;
}
void Kinetics::select(int id) {
    pick = std::clamp(id, 0, 32);
    picture = {};
}
bool Kinetics::projectable() const {
    auto L = sample().box;
    double density = 32 / (L * L * L);
    return density >= .018 - 1.e-14 && density <= .034 + 1.e-14;
}
void Kinetics::exportState(const QString &path, bool quantum) {
    QByteArray bytes;
    if (quantum) {
        // A projected cell is a starting point for equilibration at 60 K.
        Path q(ax_motion_project(system.get(), 16, 60., seed), ax_cryo_destroy);
        if (!q)
            throw std::runtime_error(ax_error());
        bytes.resize(qsizetype(ax_cryo_save_size(q.get())));
        check(ax_cryo_save(q.get(), bytes.data(), size_t(bytes.size())));
    } else
        bytes = history[index].bytes;
    QSaveFile dest(path);
    if (!dest.open(QIODevice::WriteOnly) || dest.write(bytes) != bytes.size() || !dest.commit())
        throw std::runtime_error("Не удалось сохранить состояние");
}
void Kinetics::transfer(Destination target) {
    running = false;
    if (target == Destination::Assembly && !projectable())
        throw std::runtime_error("Дождитесь сжатия куба с помощью C");
    auto destination = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (destination.isEmpty())
        destination = QDir::homePath();
    auto root = QDir(destination).filePath("AXIOM");
    if (!QDir().mkpath(root))
        throw std::runtime_error("Не удалось создать каталог опытов");
    QTemporaryDir folder(root + "/" + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss_") +
                         "H2_XXXXXX");
    if (!folder.isValid())
        throw std::runtime_error("Не удалось создать папку для нового расчёта");
    auto motion = folder.filePath("motion.axk");
    exportState(motion, false);
    if (target == Destination::Game) {
        if (!QProcess::startDetached(simulationLauncher(), {"--impulse", motion}))
            throw std::runtime_error("Не удалось открыть «Импульс» через run.sh");
        folder.setAutoRemove(false);
        return;
    }
    auto path = folder.filePath("source.axq");
    exportState(path, true);
    auto w = new Experiment(folder.filePath("run"), true, path);
    folder.setAutoRemove(false);
    w->setAttribute(Qt::WA_DeleteOnClose);
    w->show();
}
void Kinetics::choose() {
    running = false;
    auto path = QFileDialog::getOpenFileName(this, "Открыть образец", {}, "AXIOM (*.axq *.axk)");
    if (!path.isEmpty())
        readFile(path);
}
void Kinetics::saveAs(bool quantum) {
    running = false;
    if (quantum && !projectable())
        throw std::runtime_error("Для AXQ установите сторону от 9,85 до 12,11 Å");
    auto path = QFileDialog::getSaveFileName(
        this, quantum ? "Начальная конфигурация при 60 K" : "Сохранить движение",
        quantum ? "start.axq" : "motion.axk", quantum ? "AXIOM (*.axq)" : "AXIOM (*.axk)");
    if (!path.isEmpty()) {
        if (QFileInfo(path).suffix().isEmpty())
            path += quantum ? ".axq" : ".axk";
        exportState(path, quantum);
    }
}
void Kinetics::handle(Handler action) {
    message.clear();
    try {
        if (action)
            action();
    } catch (const std::exception &e) {
        running = false;
        message = QString::fromUtf8(e.what());
    }
    update();
}
void Kinetics::key(int code) {
    switch (code) {
    case Qt::Key_Space:
        running = !running;
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Right:
        running = false;
        if (index + 1 < int(history.size()))
            seek(index + 1);
        else
            advance();
        break;
    case Qt::Key_Left:
        seek(index - 1);
        break;
    case Qt::Key_Home:
        seek(0);
        break;
    case Qt::Key_End:
        seek(int(history.size()) - 1);
        break;
    case Qt::Key_PageUp:
        select(pick < 2 ? 32 : pick - 1);
        break;
    case Qt::Key_PageDown:
        select(pick % 32 + 1);
        break;
    case Qt::Key_Escape:
        select(0);
        aim = false;
        break;
    case Qt::Key_F:
        cam = Lens{};
        picture = {};
        break;
    case Qt::Key_C:
        volume(std::cbrt(32 / .0315));
        break;
    case Qt::Key_T:
        trails = !trails;
        break;
    case Qt::Key_I:
        transfer(Destination::Game);
        break;
    case Qt::Key_K:
        kick({});
        break;
    case Qt::Key_R:
        reset();
        break;
    case Qt::Key_O:
        choose();
        break;
    case Qt::Key_S:
        saveAs(false);
        break;
    case Qt::Key_A:
        transfer(Destination::Assembly);
        break;
    case Qt::Key_Q:
        saveAs(true);
        break;
    case Qt::Key_0:
        throttle(0);
        break;
    case Qt::Key_1:
        throttle(4.2);
        break;
    case Qt::Key_2:
        throttle(21);
        break;
    case Qt::Key_3:
        throttle(60);
        break;
    case Qt::Key_4:
        throttle(180);
        break;
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        volume(goal + .25);
        break;
    case Qt::Key_Minus:
        volume(goal - .25);
        break;
    }
}
void Kinetics::keyPressEvent(QKeyEvent *e) {
    handle([&] { key(e->key()); });
}
void Kinetics::slide() {
    double t = std::clamp(double(pointer.x() - sizeBar.left()) / sizeBar.width(), 0., 1.);
    volume(minimum + t * (maximum - minimum));
}
void Kinetics::plotPosition() {
    if (history.size() < 2)
        return;
    double t = std::clamp(double(pointer.x() - timeline.left()) / timeline.width(), 0., 1.);
    seek(qRound(t * (history.size() - 1)));
}
void Kinetics::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton)
        return;
    pointer = previous = press = e->pos();
    for (auto &c : controls)
        if (c.r.contains(pointer)) {
            auto action = c.call;
            if (action)
                handle(action);
            return;
        }
    if (sizeBar.adjusted(-4, -10, 4, 10).contains(pointer)) {
        slideActive = true;
        slide();
    } else if (timeline.adjusted(-4, -8, 4, 10).contains(pointer)) {
        scrub = true;
        handle([this] { plotPosition(); });
    } else if (scene.contains(pointer)) {
        if (e->modifiers() & Qt::ShiftModifier) {
            int id = lens.pick(data, pointer - scene.topLeft());
            if (id > 0)
                select(id);
            if (pick) {
                aim = true;
                running = false;
            }
        } else
            grabView = true;
    }
    update();
}
void Kinetics::mouseMoveEvent(QMouseEvent *e) {
    pointer = e->pos();
    if (slideActive)
        slide();
    if (scrub)
        handle([this] { plotPosition(); });
    if (grabView) {
        QPoint d = pointer - previous;
        cam.yaw += d.x() * .39f;
        cam.pitch = std::clamp(cam.pitch + d.y() * .39f, -89.f, 89.f);
        previous = pointer;
        picture = {};
    }
    auto cursor = scene.contains(pointer) ? Qt::OpenHandCursor : Qt::ArrowCursor;
    if (aim || timeline.contains(pointer))
        cursor = Qt::CrossCursor;
    if (grabView)
        cursor = Qt::ClosedHandCursor;
    if (slideActive || sizeBar.adjusted(-4, -8, 4, 8).contains(pointer))
        cursor = Qt::SizeHorCursor;
    for (auto &c : controls)
        if (c.r.contains(pointer)) {
            if (c.call)
                cursor = Qt::PointingHandCursor;
            if (!c.info.isEmpty())
                QToolTip::showText(e->globalPosition().toPoint(), c.info, this, c.r);
            break;
        }
    setCursor(cursor);
    update();
}
void Kinetics::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton)
        return;
    pointer = e->pos();
    if (grabView && (press - pointer).manhattanLength() < 4)
        select(lens.pick(data, pointer - scene.topLeft()));
    if (aim)
        handle([&] { kick(pointer - press); });
    grabView = scrub = slideActive = aim = false;
    update();
}
void Kinetics::wheelEvent(QWheelEvent *e) {
    if (scene.contains(e->position().toPoint())) {
        cam.zoom = std::clamp(cam.zoom * std::exp(e->angleDelta().y() * .001f), .51f, 3.8f);
        picture = {};
        update();
    }
}
void Kinetics::leaveEvent(QEvent *) {
    if (!grabView && !aim)
        pointer = {-1, -1};
    update();
}
void Kinetics::text(QRect r, const QString &label, int size, QColor col, int weight, Qt::Alignment flags) {
    p->setFont(typeface(size, weight));
    p->setPen(col);
    p->drawText(r, flags, p->fontMetrics().elidedText(label, Qt::ElideRight, r.width()));
}
void Kinetics::line(QPointF a, QPointF b, QColor col, qreal width) {
    p->setPen(QPen(col, width, Qt::SolidLine, Qt::RoundCap));
    p->drawLine(a, b);
}
void Kinetics::dot(QPointF a, double radius, QColor col) {
    p->setPen(Qt::NoPen);
    p->setBrush(col);
    p->drawEllipse(a, radius, radius);
}
void Kinetics::button(QRect r, const QString &label, Handler action, QString info, int style) {
    bool over = action && r.contains(pointer);
    auto fill = style == 3 ? QColor("#402e1e") : style == 2 ? accent : style == 1 ? active : tile;
    auto col = style == 3 ? gold : style == 2 ? bg : style == 1 ? accent : ink;
    p->setBrush(!action ? opacity(tile, 115) : over ? fill.lighter(124) : fill);
    p->setPen(QPen(!action ? border
                   : over  ? accent
                   : style ? opacity(style == 3 ? gold : accent, 127)
                           : border,
                   1));
    p->drawRoundedRect(r, 8, 8);
    text(r.adjusted(5, 0, -5, 0), label, 14, action ? col : soft, 640, Qt::AlignCenter);
    controls.push_back({r, std::move(action), info});
}
void Kinetics::header() {
    int w = width();
    p->fillRect(0, 0, w, 64, matter::panel);
    p->save();
    p->translate(38, 32);
    p->setPen(QPen(accent, 2));
    p->setBrush(Qt::NoBrush);
    for (int i = 0; i < 3; i++) {
        p->drawEllipse(QPointF(0, 0), 17, 6.6);
        p->rotate(60);
    }
    p->restore();
    dot({38, 32}, 3, accent);
    text({67, 0, 103, 63}, "AXIOM", 21, ink, 740);
    line({164, 18}, {164, 45}, border);
    text({185, 0, 184, 63}, "Движение H₂", 18, ink, 680);
    text({360, 0, w - 911, 64}, fileName, 13, dim);
    dot(QPoint(w - 520, 32), 4, running ? accent : gold);
    text({w - 508, 0, 92, 63}, running ? "Расчёт" : "Пауза", 14, running ? accent : gold, 620);
    button({w - 425, 14, 124, 36}, "Открыть…", [this] { choose(); }, "Загрузить состояние AXQ или AXK   [O]");
    button(
        {w - 293, 14, 145, 36}, "Сохранить AXK", [this] { saveAs(false); },
        "Скорости, работа, тепло и время   [S]", 1);
    button({w - 140, 14, 119, 36}, "Сброс   R", [this] { reset(); }, "Вернуть исходный образец");
    line({0, 63}, QPoint(w, 63), border);
}
void Kinetics::render(QRect a) {
    auto &s = sample();
    int w = a.width(), top = a.top(), bottom = a.bottom();
    data = {};
    data.c.material = AX_HYDROGEN;
    data.c.box = s.box;
    data.s.count = 32;
    data.m.spacing = 2.06;
    for (int i = 0; i < 32; ++i) {
        ax_body b{};
        b.id = i + 1;
        b.dense = 1;
        b.ordered = b.id == uint32_t(pick);
        b.position = s.position[i];
        b.velocity = s.velocity[i];
        data.bodies.push_back(b);
    }
    lens = cam;
    lens.selected = pick ? pick : -1;
    lens.zoom *= float(s.box / std::max(13.1, std::max(start.goal * 1.03, s.box * 1.09)));
    lens.color = Order;
    lens.chamber = false;
    lens.pan = {.055, 0};
    lens.set(a.size(), data);
    QSize res = a.size() * std::min(display.gpu.software ? .88 : 1.28, 3050. / std::max(w, a.height()));
    if (picture.isNull() || picture.size() != res)
        picture = display.draw(res, lens, data);
    p->save();
    p->setClipRect(a);
    p->drawImage(a, picture);
    auto screen = [&](QVector3D v) { return lens.project(v).toPointF() + a.topLeft(); };
    auto corner = [&](int i) {
        float d = s.box * .5f;
        return screen({i & 1 ? d : -d, i & 2 ? d : -d, i & 4 ? d : -d});
    };
    for (int i = 0; i < 8; i++)
        for (int k : {1, 2, 4})
            if (!(i & k))
                line(corner(i), corner(i | k), opacity(soft, 112), 1.25);
    if (trails) {
        for (int j = 0; j < 32; ++j) {
            bool hot = j + 1 == pick;
            int steps = hot ? 100 : 43;
            for (int i = index; i > 0 && index - i < steps; --i) {
                auto &v = history.at(i).state;
                auto &u = history.at(i - 1).state;
                QVector3D x = vec(v.position[j]) * float(s.box / v.box);
                QVector3D y = vec(u.position[j]) * float(s.box / u.box);
                if ((x - y).length() > s.box * .5)
                    continue;
                double opacityRatio = 1 - double(index - i) / steps;
                line(screen(x), screen(y), opacity(hot ? gold : accent, int((hot ? 209 : 93) * opacityRatio)),
                     hot ? 2.3 : 1.1);
            }
        }
    }
    if (pick) {
        int i = pick - 1;
        QPointF center = screen(vec(s.position[i]));
        double radius = lens.projectedRadius(data) + 4;
        p->setPen(QPen(opacity(gold, 207), 1.9));
        p->setBrush(Qt::NoBrush);
        p->drawEllipse(center, radius, radius);
        if (aim) {
            auto d = pointer - press;
            auto tip = center + d;
            line(center, tip, gold, 2.4);
            dot(tip, 5, gold);
        }
    }
    p->restore();
    text({24, top + 14, 280, 38}, "Параводород", 24, ink, 720);
    text({24, top + 53, 300, 25}, "32 центра масс    ·    классика", 14, dim);
    button(
        {w - 218, top + 19, 99, 34}, "Следы   T", [this] { trails = !trails; },
        "Показать пути в текущем размере куба", trails ? 1 : 0);
    button({w - 111, top + 19, 90, 34}, "Вид   F", [this] { key(Qt::Key_F); }, "Вернуть камеру");
    if (pick) {
        int i = pick - 1;
        auto speed = vec(s.velocity[i]).length() * 1.e5;
        auto label = s.proton[i * 2] ? QString("Ядра   %1 и %2").arg(s.proton[2 * i]).arg(s.proton[2 * i + 1])
                                     : "Исходные ядра неизвестны";
        text({24, top + 101, 205, 27}, QString("Молекула № %1").arg(pick), 16, gold, 670);
        text({24, top + 130, 205, 25}, label, 14, dim);
        text({24, top + 154, 205, 25}, fmt(speed, 0) + " м/с", 15, ink, 580);
    }
    button(
        {24, top + 202, 145, 33}, "К сборке   C", [this] { key(Qt::Key_C); },
        "Плавно установить 0,0315 молекулы/Å³");
    button(
        {24, top + 244, 145, 33}, "Импульс   I  ↗", [this] { key(Qt::Key_I); },
        "Запустить игру с координатами и скоростями из текущего кадра", 1);
    int length = qRound(lens.scale * 2), y = bottom - 24;
    line(QPoint(24, y), QPoint(24 + length, y), dim, 1.8);
    line(QPoint(24, y - 5), QPoint(24, y + 5), dim, 1.8);
    line(QPoint(24 + length, y - 5), QPoint(24 + length, y + 5), dim, 1.8);
    text({24, y - 34, 100, 23}, "2 Å", 13, ink);
    text({w - 472, bottom - 46, 448, 33}, "Щелчок — выбрать     ·     Shift + перетаскивание — толчок", 14,
         dim, 480, Qt::AlignVCenter | Qt::AlignRight);
}
void Kinetics::panel(QRect a) {
    auto &s = sample();
    int x = a.left() + 21, w = a.width() - 42, y = a.top() + 18, z = a.bottom();
    bool tight = a.height() < 735;
    auto right = Qt::AlignVCenter | Qt::AlignRight;
    p->fillRect(a, matter::panel);
    line(a.topLeft(), a.bottomLeft(), border);
    text({x, y, w, 30}, "Термостат", 18, ink, 710);
    text({x + w / 2, y, w - w / 2, 30},
         bath > 0 ? "Цель   " + fmt(bath, bath == 4.2 ? 1 : 0) + " K" : "Отключён", 14,
         bath > 0 ? accent : dim, 550, right);
    y += 39;
    int pad = 6;
    std::array<double, 5> baths{0, 4.2, 21, 60, 180};
    for (int i = 0; i < 5; ++i) {
        double t = baths[i];
        int u = w * i / 5, b = w * (i + 1) / 5;
        auto name = t == 0 ? "Выкл" : fmt(t, t == 4.2 ? 1 : 0);
        button(
            {x + u, y, b - u - (i == 4 ? 0 : pad), 35}, name, [this, t] { throttle(t); },
            (t > 0 ? "Температура резервуара, K" : "Отключить резервуар") + QString("   [%1]").arg(i),
            bath == t ? 1 : 0);
    }
    y += tight ? 48 : 57;
    line(QPoint(x, y), QPoint(x + w, y), border);
    y += tight ? 11 : 17;
    text({x, y, w, 30}, "Сторона куба", 17, ink, 680);
    text({x + w / 2, y, w - w / 2, 30}, fmt(s.box, 3) + " Å", 17, blue, 630, right);
    y += 36;
    sizeBar = {x + 6, y + 5, w - 12, 9};
    auto level = [&](double v) {
        return sizeBar.x() + sizeBar.width() * std::clamp((v - minimum) / (maximum - minimum), 0., 1.);
    };
    auto cy = sizeBar.center().y();
    line(sizeBar.topLeft() + QPoint(0, 4), sizeBar.topRight() + QPoint(0, 4), border, 4.5);
    line(QPointF(level(minimum), cy), QPointF(level(s.box), cy), blue, 4.5);
    dot(QPointF(level(goal), cy), 6, ink);
    y += 23;
    text({x, y, w / 2, 24}, "9,85 Å", 12, dim);
    text({x + w / 2, y, w - w / 2, 24}, "16,95 Å", 12, dim, 480, right);
    text({x + 63, y, w - 126, 24}, "Цель   " + fmt(goal, 2) + " Å", 13, blue, 580, Qt::AlignCenter);
    y += tight ? 34 : 43;
    line(QPoint(x, y), QPoint(x + w, y), border);
    y += tight ? 7 : 13;
    auto row = [&](QString label, QString value, QColor col = ink) {
        text({x, y, w * 55 / 100, 27}, label, 14, dim);
        text({x + w * 49 / 100, y, w - w * 49 / 100, 27}, value, 15, col, 590, right);
        y += tight ? 26 : 31;
    };
    row("Температура", fmt(s.temperature, 1) + " K", accent);
    row("Плотность", fmt(32 * 2 * 1.00782503223 * 1660.53906660 / std::pow(s.box, 3), 2) + " кг/м³");
    row("Порядок Q₆", fmt(s.q6, 3), gold);
    row("Мин. расстояние", fmt(s.closest, 2) + " Å");
    row("Энергия 32 H₂", fmt(s.kinetic + s.potential, 4) + " эВ");
    row("Полная работа", fmt(s.work, 4) + " эВ");
    row("Теплообмен", fmt(s.heat, 4) + " эВ");
    row("Невязка", fmt((balance(s) - balance(start.state)) * 1.e6, 2) + " мкэВ");
    y += tight ? 7 : 14;
    line(QPoint(x, y), QPoint(x + w, y), border);
    y += tight ? 8 : 16;
    int bar = z - 100;
    QString note =
        "Сумма кинетической и потенциальной энергий 32 центров. Вращение и колебания внутри молекул опущены.";
    if (!projectable())
        note = "Для начала квантового расчёта выберите сторону куба до 12,11 Å. Состояние движения можно "
               "сохранить в AXK.";
    QRect info(x, y, w, bar - y - 7);
    p->setPen(dim);
    p->setFont(typeface(tight ? 13 : 14));
    if (p->boundingRect(info, Qt::TextWordWrap, note).height() <= info.height())
        p->drawText(info, Qt::TextWordWrap, note);
    button({x, bar, w, 37}, pick ? QString("Толчок    ·    H₂ № %1      [K]").arg(pick) : "Выберите молекулу",
           pick ? Handler([this] { kick({}); }) : Handler{}, "Добавить импульс   [K]", 3);
    button({x, bar + 45, w - 93, 37}, "Самосборка   ↗",
           projectable() ? Handler([this] { transfer(Destination::Assembly); }) : Handler{},
           "Сохранить AXK и запустить расчёт из текущих позиций   [A]", 2);
    button({x + w - 85, bar + 45, 85, 37}, "AXQ   ↓",
           projectable() ? Handler([this] { saveAs(true); }) : Handler{},
           "Записать координаты во все 16 начальных срезов AXQ   [Q]", 1);
}
void Kinetics::transport(QRect a) {
    int w = a.width(), y = a.top(), z = a.bottom();
    p->fillRect(a, matter::panel);
    line(a.topLeft(), a.topRight(), border);
    auto color = thermalChart ? accent : gold;
    auto field = [&](int i) { return thermalChart ? history[i].state.temperature : history[i].state.q6; };
    double high = thermalChart ? 10. : .65;
    if (thermalChart)
        for (auto &r : history)
            high = std::max(high, std::ceil(r.state.temperature / 10.) * 10.);
    int n = int(history.size());
    text({22, y + 7, 215, 34}, fmt(sample().time, 0) + " фс", 19, ink, 710);
    text({192, y + 7, w - 465, 34}, QString("Шагов    %1     ·     Δt = 0,25 фс").arg(sample().steps), 14,
         dim, 530);
    button(
        {w - 260, y + 8, 137, 32}, "Температура", [this] { thermalChart = true; },
        "Кинетическая температура центров масс, K", thermalChart ? 1 : 0);
    button(
        {w - 115, y + 8, 94, 32}, "Порядок", [this] { thermalChart = false; }, "Глобальный параметр Q₆",
        thermalChart ? 0 : 3);
    timeline = QRect(QPoint(61, y + 53), QPoint(w - 26, z - 69));
    auto x = [&](int i) { return timeline.left() + timeline.width() * double(i) / std::max(n - 1, 1); };
    auto py = [&](double f) { return timeline.bottom() - timeline.height() * std::clamp(f / high, 0., 1.); };
    for (double f : {0., high * .5, high}) {
        line(QPointF(timeline.left(), py(f)), QPointF(timeline.right(), py(f)), border);
        text({4, qRound(py(f)) - 12, 48, 24}, fmt(f, thermalChart ? 0 : 2), 12, dim, 480,
             Qt::AlignVCenter | Qt::AlignRight);
    }
    QPainterPath past, future;
    for (int i = 0; i < n; ++i) {
        QPointF point(x(i), py(field(i)));
        if (!i)
            past.moveTo(point);
        else if (i <= index)
            past.lineTo(point);
        else
            future.lineTo(point);
        if (i == index)
            future.moveTo(point);
        if (i && history[i].bath != history[i - 1].bath)
            line(QPointF(x(i), timeline.top()), QPointF(x(i), timeline.bottom()), opacity(blue, 124));
    }
    p->strokePath(past, QPen(color, 1.8));
    p->strokePath(future, QPen(soft, 1.6));
    line(QPointF(x(index), timeline.top() - 2), QPointF(x(index), timeline.bottom() + 4), dim, 1.3);
    dot(QPointF(x(index), py(field(index))), 4.8, color);
    button(
        {21, z - 52, 141, 36}, running ? "Пауза" : "▶   Старт", [this] { key(Qt::Key_Space); },
        "Продолжить отсюда. Новые шаги заменят будущие кадры.   [Пробел]", running ? 1 : 2);
    button({171, z - 52, 48, 36}, "←", [this] { seek(index - 1); }, "Предыдущий кадр");
    button({227, z - 52, 48, 36}, "→", [this] { key(Qt::Key_Right); }, "Следующий кадр");
    for (int i = 0; i < 3; ++i)
        button(
            {302 + 59 * i, z - 52, 53, 36}, QString("×%1").arg(1 << i), [this, i] { stride = 1 << i; },
            "Сколько кадров считать до обновления окна", stride == (1 << i) ? 1 : 0);
    text({490, z - 52, w - 513, 36}, QString("История    %1 / %2").arg(index + 1).arg(n), 14, dim, 560,
         Qt::AlignVCenter | Qt::AlignRight);
}
void Kinetics::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    p = &painter;
    p->setRenderHint(QPainter::Antialiasing);
    int w = width(), h = height(), side = std::clamp(w / 4, 336, 400), edge = w - side,
        low = h - std::clamp(h / 4, 190, 258);
    controls.clear();
    p->fillRect(rect(), bg);
    try {
        header();
        scene = {0, 64, edge, low - 64};
        render(scene);
        transport({0, low, edge, h - low});
        panel({edge, 64, side, h - 64});
    } catch (const std::exception &e) {
        running = false;
        message = QString::fromUtf8(e.what());
    }
    if (!message.isEmpty()) {
        p->fillRect(18, 72, edge - 36, 42, QColor("#472a2a"));
        text({33, 72, edge - 68, 42}, message, 15, rose, 620);
    }
    p = nullptr;
}
int Kinetics::demo(const QString &dir, bool film) {
    int encoded = 0;
    if (film)
        resize(1280, 800);
    auto record = [&](int repeats = 1) {
        if (!film)
            return;
        auto frame = grab().toImage().convertToFormat(QImage::Format_RGBA8888);
        if (frame.size() != QSize(1280, 800) || frame.bytesPerLine() != 5120 || !message.isEmpty())
            throw std::runtime_error("Invalid motion frame");
        auto bytes = size_t(frame.sizeInBytes());
        for (int i = 0; i < repeats; ++i) {
            if (std::fwrite(frame.constBits(), 1, bytes, stdout) != bytes)
                throw std::runtime_error("Movie pipe closed");
            ++encoded;
        }
    };
    auto snap = [&](QString tag) {
        auto path = QDir(dir).filePath(tag + ".png");
        auto image = grab();
        if (!message.isEmpty())
            throw std::runtime_error(message.toStdString());
        if (!image.save(path))
            throw std::runtime_error("Cannot record dynamics");
    };
    auto require = [](bool ok, const char *why) {
        if (!ok)
            throw std::runtime_error(why);
    };
    auto input = [&](int code) {
        QKeyEvent e(QEvent::KeyPress, code, Qt::NoModifier);
        QApplication::sendEvent(this, &e);
        require(message.isEmpty(), "Key input error");
    };
    auto steps = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            advance();
            record();
        }
    };
    snap("initial");
    exportState(QDir(dir).filePath("initial.axk"), false);
    record(75);
    double q0 = sample().q6;
    input(Qt::Key_Space);
    steps(24);
    auto point = history[index].bytes;
    steps(10);
    auto future = history[index].bytes;
    seek(24);
    require(history[index].bytes == point, "Seek failed");
    input(Qt::Key_Space);
    steps(10);
    require(history[index].bytes == future, "Timeline diverged");
    seek(24);
    int target = 1;
    double near = -1e30;
    for (int id = 0; id < 32; ++id) {
        auto z = lens.project(vec(sample().position[id])).z();
        if (z > near) {
            near = z;
            target = id + 1;
        }
    }
    select(target);
    record(36);
    input(Qt::Key_K);
    exportState(QDir(dir).filePath("kick.axk"), false);
    require(index == 25 && history.size() == 26 && sample().work != 0, "Branch impulse failed");
    input(Qt::Key_4);
    volume(14.);
    steps(161);
    snap("heating");
    record(30);
    steps(140);
    input(Qt::Key_Space);
    require(!projectable() && sample().temperature > 60 && !running, "Heat and expand");
    thermalChart = false;
    snap("expanded");
    record(70);
    if (!film) {
        resize(1060, 730);
        snap("small");
    }
    auto path = QDir(dir).filePath("exercise.axk");
    exportState(path, false);
    Kinetics b(path, false);
    require(b.start.bytes == history[index].bytes, "Saved motion does not match");
    b.bath = bath;
    b.advance();
    advance();
    require(b.history[b.index].bytes == history[index].bytes, "Motion restore changes next frame");
    if (!film)
        resize(1400, 890);
    double qhot = sample().q6;
    input(Qt::Key_2);
    input(Qt::Key_C);
    steps(340);
    input(Qt::Key_0);
    steps(20);
    running = false;
    snap("repacked");
    exportState(QDir(dir).filePath("repacked.axk"), false);
    record(84);
    if (film)
        std::fprintf(stderr, "%d motion frames at 30 fps\n", encoded);
    require(history.size() == capacity && projectable(), "Missing motion history");
    auto projected = QDir(dir).filePath("new.axq");
    exportState(projected, true);
    QFile file(projected);
    require(file.open(QIODevice::ReadOnly), "Missing AXQ output");
    auto bytes = file.readAll();
    Path q(ax_cryo_load(bytes.constData(), size_t(bytes.size())), ax_cryo_destroy);
    require(bool(q), "Cannot read PIMC projection");
    ax_sample s{};
    check(ax_cryo_observe(q.get(), &s));
    require(s.beads == 16 && s.temperature == 60. && s.sweeps == 0, "Projection parameters");
    for (int i = 0; i < 32; ++i) {
        const auto &p = s.bead[i];
        const auto &v = sample().position[i];
        require(p.x == v.x && p.y == v.y && p.z == v.z, "Moved a molecular site");
    }
    double dx = std::abs(balance(sample()) - balance(start.state));
    std::fprintf(stderr, "Classical motion t=%.1f fs Q6 %.6f -> %.6f -> %.6f   dE %.9g eV\n", sample().time,
                 q0, qhot, sample().q6, dx);
    require(dx < .002, "Motion energy residual");
    input(Qt::Key_R);
    require(!index && !running && history.size() == 1 && history.front().bytes == start.bytes, "Reset");
    return 0;
}
} // namespace matter
