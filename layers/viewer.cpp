#include "viewer.hpp"
#include "command.hpp"
#include "matter/style.hpp"
#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QDesktopServices>
#include <QPainterPath>
#include <QPushButton>
#include <QUrl>
#include <QUuid>
#include <QDateTime>
#include <QFormLayout>
#include <QLabel>
#include <QMenu>
#include <QDialogButtonBox>
#include <QCloseEvent>
#include <QSaveFile>
#include <QTemporaryDir>

namespace layers {
using namespace matter;
namespace {
const QStringList titles{"Сжатие", "Выдержка", "9 K", "21 K", "Нагрев", "12 K", "6 K", "4,2 K"};
const QStringList examples{"ГПУ", "ГЦК", "Смешанная", "ГПУ с полем"};
const QStringList notes{
    "Сжатие 24 ячеек",          "Поиск порядка",        "Охлаждение центров", "Квантовые пути",
    "Отдельная копия при 60 K", "Расширение при 1 атм", "Уточнение путей",    "Объём при 1 атм"};
const std::array<std::string, 4> dirs{"free", "cube", "mix", "hex"};
constexpr int top = 106;
QString qpath(const fs::path &path) {
    return QString::fromStdString(path.string());
}

QString docs() {
    auto p = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return (p.isEmpty() ? QDir::homePath() : p) + "/AXIOM";
}
fs::path demo(int i) {
    return samples() / "layers" / dirs.at(i);
}
QColor tone(int i) {
    return i == 0 ? accent : i == 1 ? blue : i == 2 ? gold : dim;
}
QString kind(const std::string &code) {
    if (code.size() != 6 || code == "------")
        return "Слои не определены";
    int hex = 0;
    for (int k = 0; k < 6; k++)
        hex += code[(k + 5) % 6] == code[(k + 1) % 6];
    return hex == 6 ? "Гексагональная" : hex == 0 ? "Кубическая" : "Смешанная";
}
} // namespace
Viewer::Viewer(fs::path dir, bool live) {
    setWindowTitle("AXIOM    /    Параводород    ·    96 молекул");
    setMinimumSize(1080, 740);
    resize(1400, 900);
    setMouseTracking(true);
    clock.setTimerType(Qt::PreciseTimer);
    connect(&clock, &QTimer::timeout, this, [this] { tryDo([this] { tick(); }); });
    exporter.setProcessChannelMode(QProcess::MergedChannels);
    connect(&exporter, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            exportTrack.reset();
            notify("Не запустился модуль экспорта 3D");
        }
    });
    connect(&exporter, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exit) {
        exportTrack.reset();
        auto log = QString::fromUtf8(exporter.readAll()).trimmed();
        if (exit == QProcess::NormalExit && !code && QFileInfo(exportPath).size() > 0) {
            notify("3D   ·   " + QDir::toNativeSeparators(exportPath));
            if (launchScene) {
                const auto runner = qEnvironmentVariable("AXIOM_RUNNER", qpath(home() / "run.sh"));
                if (!QProcess::startDetached(runner, {"--gallery", exportPath}))
                    notify("Сцена сохранена. Не удалось открыть Godot");
            }
        } else {
            std::fprintf(stderr, "%s\n", log.toUtf8().constData());
            notify("Не удалось сохранить 3D   ·   " + log.section('\n', -1));
        }
    });
    job.setProcessChannelMode(QProcess::MergedChannels);
    connect(&job, &QProcess::readyReadStandardOutput, this,
            [this] { detail = (detail + QString::fromUtf8(job.readAllStandardOutput())).right(4096); });
    connect(&job, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            notify("Не удалось запустить расчёт");
    });
    connect(&job, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        tryDo([&] {
            bool interrupted = stopRequested;
            stopRequested = false;
            beat = 0;
            tick();
            if (interrupted)
                notify(timeline ? "Расчёт остановлен. Нажмите «Продолжить» для возврата."
                                : "Подготовка исходных камер отменена");
            else if (code) {
                std::fprintf(stderr, "%s\n", detail.toUtf8().constData());
                notify("Остановка   ·   " + detail.trimmed().section('\n', -1));
            } else
                notify("Расчёт завершён");
        });
    });
    reset();
    open(dir.empty() ? demo(0) : dir);
    if (live)
        clock.start(display.gpu.software ? 70 : 33);
}
void Viewer::tryDo(Handler h) {
    try {
        h();
    } catch (const std::exception &e) {
        running = false;
        follow = false;
        notify(QString::fromUtf8(e.what()));
        std::fprintf(stderr, "Layers: %s\n", e.what());
    }
}
void Viewer::notify(QString s) {
    status = s;
    waitNotice = 110;
    update();
}
void Viewer::reset() {
    camera = {};
    camera.pitch = 11;
    camera.yaw = -21;
    camera.zoom = 1.02f;
    selection = 0;
    planeIndex = -1;
    local = false;
    rings.clear();
    pattern.reset();
    awaiting = false;
    changed();
}
void Viewer::open(fs::path dir, int scene, int index) {
    auto book = std::make_unique<Timeline>(dir);
    traceLeave();
    driving = false;
    current = fs::absolute(dir);
    timeline = std::move(book);
    preset = -1;
    for (int i = 0; i < int(dirs.size()); i++)
        if (current.lexically_normal() == demo(i).lexically_normal())
            preset = i;
    tab = -1;
    frame = 0;
    running = false;
    follow = false;
    selection = 0;
    local = false;
    rings.clear();
    pattern.reset();
    awaiting = false;
    status.clear();
    error.clear();
    if (timeline->latest >= 0)
        choose(scene < 0 || timeline->page[scene].empty() ? timeline->latest : scene, index);
    else
        changed();
}
void Viewer::example(int i) {
    if (active()) {
        notify("Остановите расчёт, чтобы открыть другой образец");
        return;
    }
    auto scan = bool(pattern) || awaiting;
    open(demo(i), tab, sizeHere() && frame + 1 < sizeHere() ? frame : -1);
    if (scan && tab >= Search)
        diffraction();
}
void Viewer::choose(int stage, int index) {
    if (!timeline || stage < 0 || stage >= Stages || timeline->page[stage].empty())
        return;
    traceLeave();
    driving = false;
    rings.clear();
    pattern.reset();
    awaiting = false;
    if (tab != stage)
        planeIndex = -1;
    tab = stage;
    frame = index < 0 ? sizeHere() - 1 : std::clamp(index, 0, sizeHere() - 1);
    running = false;
    follow = false;
    changed();
}
void Viewer::play() {
    if (!sizeHere())
        return;
    follow = false;
    if (rings.empty() && frame + 1 >= sizeHere())
        frame = 0;
    running = !running;
    changed();
}
void Viewer::tick() {
    if (pending.valid() && pending.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready)
        signalReady();
    if (waitNotice && !--waitNotice) {
        status.clear();
        update();
    }
    if (++beat % 9 == 1 && ((!timeline && fs::is_regular_file(current / "plan.txt")) ||
                            (timeline && !timeline->complete && preset < 0))) {
        bool more = false;
        if (!timeline) {
            open(current);
            follow = true;
            more = true;
        } else
            more = timeline->update();
        if (more && follow && timeline->latest >= 0) {
            choose(timeline->latest);
            follow = true;
        }
        if (active() || more)
            update();
    }
    if (reconstruct.valid())
        pumpTrace();
    if (atOrigin) {
        traceTick();
        return;
    }
    if (driving) {
        driveTick();
        return;
    }
    if (!running || !sizeHere())
        return;
    if (!rings.empty()) {
        advancePath(1);
        return;
    }
    if (frame + 1 >= sizeHere())
        running = false;
    else
        ++frame;
    changed();
}
void Viewer::load() {
    if (active()) {
        notify("Сначала остановите расчёт");
        return;
    }
    auto p = QFileDialog::getExistingDirectory(this, "Папка опыта с 96 молекулами", docs());
    if (!p.isEmpty())
        open(p.toStdString());
}
void Viewer::save() {
    QString name = QFileDialog::getSaveFileName(this, "Сохранить кадр", QDir::homePath() + "/AXIOM-96.png",
                                                "PNG (*.png)");
    if (name.isEmpty())
        return;
    status.clear();
    if (!name.endsWith(".png", Qt::CaseInsensitive))
        name += ".png";
    notify(grab().save(name, "PNG") ? "Кадр сохранён" : "Ошибка сохранения");
}
QStringList Viewer::thermalArgs(bool own, Lab instrument) const {
    QStringList params;
    switch (instrument) {
    case Lab::Heat:
        params << "--thermal";
        break;
    case Lab::Pressure:
        params << "--isobar";
        break;
    case Lab::Response:
        params << "--response";
        break;
    case Lab::Vacuum:
        params << "--vacuum";
        break;
    }
    if (!own)
        return params;
    if (instrument == Lab::Vacuum) {
        if (!timeline || active() || !fs::is_directory(current / "input/1/origin/feed"))
            return {};
        params << qpath(fs::absolute(current));
        if (selection > 0 && selection <= count)
            params << "--molecule" << QString::number(selection);
        return params;
    }
    if (!timeline || active() || driving || atOrigin || (tab != P4 && tab != Hot) || !sizeHere() ||
        obs().index != totals[tab])
        return {};
    auto snapshot = current / (std::string(names[tab]) + ".axp");
    if (!fs::is_regular_file(snapshot))
        return {};
    params << qpath(fs::absolute(snapshot));
    if (instrument != Lab::Heat && selection > 0 && selection <= count)
        params << "--molecule" << QString::number(selection);
    return params;
}
void Viewer::thermal(bool own, Lab instrument) {
    auto params = thermalArgs(own, instrument);
    if (params.isEmpty()) {
        notify(instrument == Lab::Vacuum ? "Нужны исходные камеры и завершённый расчёт"
                                         : "Нужен последний кадр при 4,2 или 60 K   [End]");
        return;
    }
    running = false;
    const auto runner = qEnvironmentVariable("AXIOM_RUNNER", qpath(home() / "run.sh"));
    if (!QProcess::startDetached(runner, params))
        notify("Не удалось открыть опыт");
}
void Viewer::sceneMenu() {
    if (!timeline || active() || !sizeHere())
        return;
    running = false;
    QMenu menu(this);
    menu.setStyleSheet("QMenu{background:#101f31;border:1px solid #344962;padding:6px;color:#eff7ff;}"
                       "QMenu::item{padding:9px 18px;font-size:15px;}"
                       "QMenu::item:selected{background:#185456;color:#7bf4dd;}"
                       "QMenu::item:disabled{color:#7790aa;}"
                       "QMenu::separator{height:1px;background:#344962;margin:4px 10px;}");
    auto *view = menu.addAction("Открыть в Godot     Ctrl+G");
    auto *exportGlb = menu.addAction("Сохранить GLB       Ctrl+E");
    menu.addSeparator();
    auto *play = menu.addAction("Свой сдвиг 3D   ·   эта заготовка");
    menu.addAction("Галерея образцов 3D");
    menu.addSeparator();
    auto *heat = menu.addAction("Нагрев   ·   пять температур     Ctrl+T");
    auto *heatOwn = menu.addAction("Нагреть этот образец     Ctrl+Shift+T");
    heatOwn->setEnabled(!thermalArgs(true).isEmpty());
    auto *example = menu.addAction("Отклик   ·   пример     Ctrl+R");
    auto *poke = menu.addAction("Толкнуть молекулу здесь     Ctrl+Shift+R");
    poke->setEnabled(!thermalArgs(true, Lab::Response).isEmpty());
    auto *pressure = menu.addAction("Давление   ·   пример     Ctrl+D");
    auto *ownPressure = menu.addAction("Давление на этот образец     Ctrl+Shift+D");
    ownPressure->setEnabled(!thermalArgs(true, Lab::Pressure).isEmpty());
    auto *vacuum = menu.addAction("Те же камеры в вакууме     Ctrl+V");
    vacuum->setEnabled(!thermalArgs(true, Lab::Vacuum).isEmpty());
    menu.addSeparator();
    auto *show = menu.addAction("Открыть папку экспорта");
    auto &source = timeline->page[Quench];
    play->setEnabled(!source.empty() && source.back().pattern != "------");
    auto *action = menu.exec(mapToGlobal(QPoint(width() - 421, 51)));
    if (!action)
        return;
    if (action == heat || action == heatOwn || action == example || action == poke) {
        thermal(action == heatOwn || action == poke,
                action == example || action == poke ? Lab::Response : Lab::Heat);
        return;
    }
    if (action == pressure || action == ownPressure || action == vacuum) {
        thermal(action != pressure, action == vacuum ? Lab::Vacuum : Lab::Pressure);
        return;
    }
    if (action == view || action == exportGlb) {
        exportScene(action == view);
        return;
    }
    if (action == show) {
        QDir().mkpath(docs());
        QDesktopServices::openUrl(QUrl::fromLocalFile(docs()));
        return;
    }
    const auto runner = qEnvironmentVariable("AXIOM_RUNNER", qpath(home() / "run.sh"));
    const QStringList args =
        action == play ? QStringList{"--live96", qpath(current)} : QStringList{"--gallery"};
    if (!QProcess::startDetached(runner, args))
        notify("Не удалось открыть Godot");
}
void Viewer::exportScene(bool openInGodot) {
    if (!timeline || active() || !sizeHere()) {
        notify("Дождитесь завершения расчёта или остановите его");
        return;
    }
    if (exporter.state() != QProcess::NotRunning) {
        notify("Предыдущая сцена ещё сохраняется");
        return;
    }
    running = false;
    QString title;
    QStringList options;
    if (atOrigin) {
        title = "Atoms-" + QString::number(selection);
        options = {"--mode", "atoms", "--molecule", QString::number(selection)};
    } else if (driving) {
        if (rig().last() < 1) {
            notify("Сначала примените силу к слою");
            return;
        }
        auto track = std::make_unique<QTemporaryDir>();
        auto file = track->filePath("drive.axd");
        require(track->isValid() && ax96_save(rig().world.get(), file.toStdString().c_str()) == 0,
                "Не удалось записать траекторию");
        exportTrack = std::move(track);
        title = "Shift";
        options = {"--mode", "pulse", "--track", file};
    } else if (tab == Feed) {
        title = "Compression";
        options = {"--mode", "compression"};
    } else {
        if (obs().index != totals[tab]) {
            notify("Для снимка GLB перейдите в конец этапа   [End]");
            return;
        }
        title = QString::fromStdString(names[tab]);
        int slice = !rings.empty() ? pathIndex + 1 : slices ? 1 : 0;
        options = {"--stage", title, "--slice", QString::number(slice)};
        if (slice)
            title += "-Slice-" + QString::number(slice);
    }
    require(QDir().mkpath(docs()), "Не удалось создать папку AXIOM");
    exportPath = docs() + "/" + title + "-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") +
                 "-" + QUuid::createUuid().toString(QUuid::Id128).left(5) + ".glb";
    launchScene = openInGodot;
    notify("Сохраняю сцену для игрового редактора…");
    exporter.start(qEnvironmentVariable("AXIOM_RUNNER", qpath(home() / "run.sh")),
                   QStringList{"--export96", qpath(current), exportPath} + options);
}
void Viewer::start(QStringList params, QString path) {
    if (active())
        return;
    if (path.isEmpty())
        path = docs() + "/96_" + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss_") +
               QUuid::createUuid().toString(QUuid::Id128).left(5);
    traceLeave();
    driving = false;
    detail.clear();
    status.clear();
    error.clear();
    current = path.toStdString();
    preset = -1;
    if (!params.contains("--resume")) {
        rings.clear();
        pattern.reset();
        awaiting = false;
        timeline.reset();
        tab = -1;
        frame = selection = 0;
        local = false;
        planeIndex = -1;
    }
    follow = true;
    running = false;
    beat = 0;
    fresh = params.removeAll("--birth96") > 0;
    if (fresh) {
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("AXIOM_LAYERS", QCoreApplication::applicationFilePath());
        job.setProcessEnvironment(env);
        job.start(qEnvironmentVariable("AXIOM_RUNNER", qpath(home() / "run.sh")),
                  QStringList{"--birth96", path} + params);
    } else
        job.start(QCoreApplication::applicationFilePath(), QStringList{"--pack96", path} + params);
    changed();
}
void Viewer::stop() {
    if (!active() || stopRequested)
        return;
    stopRequested = true;
    job.terminate();
}
void Viewer::generate(bool configure, bool classical, QString path) {
    tryDo([&] {
        if (configure) {
            create(true);
            return;
        }
        QStringList args{"--birth96", "--seed", "31", "--glide", "48", "--field", "0"};
        if (classical)
            args << "--classical";
        start(args, path);
    });
}
void Viewer::create(bool full) {
    if (active())
        return;
    QDialog d(this);
    d.setWindowTitle("Новый опыт   /   96 H₂");
    d.setMinimumWidth(508);
    d.setStyleSheet(
        "QWidget{background:#101925;color:#edf4ff;font:15px 'Noto Sans';}"
        "QComboBox,QSpinBox,QDoubleSpinBox{background:#192c40;min-height:31px;border:1px solid "
        "#38516d;border-radius:4px;padding-left:9px;}"
        "QPushButton{background:#20374c;padding:9px 16px;border:0;border-radius:6px;}"
        "QPushButton:hover{background:#2c4c6a;}QPushButton:default{background:#5de5c9;color:#0b111c;}");
    QFormLayout form(&d);
    form.setContentsMargins(26, 22, 26, 22);
    form.setVerticalSpacing(11);
    QComboBox group, stopAt;
    group.addItems({"A   ·   исходные ячейки 1–24", "B   ·   ячейки 25–48", "C   ·   ячейки 49–72",
                    "D   ·   ячейки 73–96"});
    stopAt.addItems(
        {"До 9 K   ·   классическая модель", "Две квантовые ветки", "До 4,2 K   ·   с расчётом объёма"});
    if (full)
        stopAt.setCurrentIndex(2);
    QCheckBox charges("Рассчитать заново от свободных зарядов");
    charges.setChecked(true);
    QWidget choices;
    QHBoxLayout layout(&choices);
    layout.setContentsMargins(0, 0, 0, 0);
    QSpinBox seed, glide;
    seed.setRange(1, 2147483647);
    seed.setValue(31);
    glide.setRange(0, 64);
    glide.setValue(48);
    QPushButton random("Случайное");
    connect(&random, &QPushButton::clicked, &d,
            [&] { seed.setValue(int(std::min<u64>(randomSeed(), 2147483647))); });
    layout.addWidget(&seed, 1);
    layout.addWidget(&random);
    QDoubleSpinBox temperature, density, field;
    density.setDecimals(4);
    density.setRange(.030, .045);
    density.setSingleStep(.0005);
    density.setValue(.041);
    temperature.setRange(15, 80);
    temperature.setValue(48);
    temperature.setDecimals(1);
    field.setRange(0, 96);
    field.setValue(0);
    field.setDecimals(1);
    form.addRow("Входные ячейки", &group);
    form.addRow(&charges);
    form.addRow("Зерно", &choices);
    form.addRow("Концентрация, Å⁻³", &density);
    form.addRow("Выдержка, K", &temperature);
    form.addRow("Поле вдоль z, K", &field);
    form.addRow("Сдвиги за проход", &glide);
    form.addRow("Длительность", &stopAt);
    QLabel note("Сдвиги пробуются при 9 K. Ноль отключает сдвиги или поле. После подготовки камер опыт "
                "можно прервать и продолжить. Полный расчёт займёт несколько минут.");
    note.setWordWrap(true);
    note.setFixedWidth(478);
    note.setMinimumHeight(90);
    note.setStyleSheet("color:#a7bfd6");
    form.addRow(&note);
    QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons.button(QDialogButtonBox::Ok)->setText("Начать");
    buttons.button(QDialogButtonBox::Cancel)->setText("Отмена");
    connect(&buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(&buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    form.addRow(&buttons);
    if (d.exec() != QDialog::Accepted)
        return;
    QStringList args{
        "--group", group.currentText().left(1),          "--seed",    QString::number(seed.value()),
        "--bath",  QString::number(temperature.value()), "--density", QString::number(density.value()),
        "--field", QString::number(field.value()),       "--glide",   QString::number(glide.value())};
    if (charges.isChecked())
        args << "--birth96";
    if (stopAt.currentIndex() < 2)
        args << (stopAt.currentIndex() ? "--quick" : "--classical");
    start(args);
}
void Viewer::echo() {
    if (!timeline || !timeline->complete)
        return;
    const auto runner = qEnvironmentVariable("AXIOM_RUNNER", qpath(home() / "run.sh"));
    if (!QProcess::startDetached(runner, {"--echo", qpath(current / "medium.axv")}))
        notify("Не удалось запустить игру");
}
void Viewer::closeEvent(QCloseEvent *e) {
    clock.stop();
    if (exporter.state() != QProcess::NotRunning) {
        exporter.disconnect(this);
        if (!exporter.waitForFinished(1800)) {
            exporter.terminate();
            if (!exporter.waitForFinished(800)) {
                exporter.kill();
                exporter.waitForFinished(1000);
            }
        }
    }
    if (active()) {
        job.disconnect(this);
        job.terminate();
        if (!job.waitForFinished(1800)) {
            job.kill();
            job.waitForFinished(1400);
        }
    }
    e->accept();
}
void Viewer::text(int x, int y, const QString &str, int px, QColor color, int weight, int width,
                  int alignment) {
    g->setFont(typeface(px, weight));
    g->setPen(color);
    QFontMetrics fm(g->font());
    QString visible = width > 0 ? fm.elidedText(str, Qt::ElideRight, width) : str;
    int a = alignment == 1   ? fm.horizontalAdvance(visible) / 2
            : alignment == 2 ? fm.horizontalAdvance(visible)
                             : 0;
    g->drawText(x - a, y + (fm.ascent() - fm.descent()) / 2, visible);
}
void Viewer::line(QPointF a, QPointF b, QColor c, double width) {
    g->setPen(QPen(c, width, Qt::SolidLine, Qt::RoundCap));
    g->drawLine(a, b);
}
void Viewer::dot(QPointF a, double radius, QColor c) {
    g->setBrush(c);
    g->setPen(Qt::NoPen);
    g->drawEllipse(a, radius, radius);
}
void Viewer::rectFill(QRect r, QColor c, QColor rim, int radius) {
    g->setBrush(c);
    g->setPen(QPen(rim, 1));
    g->drawRoundedRect(r.adjusted(0, 0, -1, -1), radius, radius);
}
void Viewer::button(QRect r, QString title, Handler call, QString info, bool enabled, int px, bool bright,
                    QColor chosen) {
    bool over = call && r.contains(hover);
    QColor c = !call ? soft : bright ? bg : chosen.isValid() ? chosen : enabled ? accent : ink;
    rectFill(r,
             bright    ? (over ? accent.lighter(115) : accent)
             : !call   ? pale
             : enabled ? matter::active
             : over    ? QColor("#273c53")
                       : tile,
             bright    ? accent
             : enabled ? opacity(accent, 115)
             : over    ? soft
                       : border);
    text(r.center().x() + 1, r.center().y() + 1, title, px, c, bright || enabled ? 700 : 550, r.width() - 8,
         1);
    if (call)
        actions.push_back({r, std::move(call), info});
}
void Viewer::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    g = &painter;
    try {
        body();
    } catch (const std::exception &e) {
        error = QString::fromUtf8(e.what());
        running = follow = false;
    }
    if (!error.isEmpty()) {
        g->fillRect(rect(), bg);
        text(32, height() / 2, error, 18, rose, 600, width() - 64);
    }
    g = nullptr;
}
void Viewer::body() {
    actions.clear();
    g->fillRect(rect(), bg);
    split = width() - std::clamp(int(width() * .277), 338, 398);
    bottom = height() - std::clamp(int(height() * .186), 148, 194);
    scene = {0, top, split, bottom - top};
    headerBar();
    if (atOrigin)
        traceDraw();
    else if (driving)
        driveScreen();
    else if (pattern) {
        paintScene();
        signalGraph();
        signalInspector();
    } else if (!rings.empty()) {
        pathScene();
        pathGraph();
        pathInspector();
    } else if (tab >= 0 && timeline) {
        paintScene();
        graph();
        inspector();
    } else
        paused();
    if (!status.isEmpty()) {
        QRect toast(24, bottom - 67, split - 48, 46);
        rectFill(toast, pale, opacity(blue, 144), 10);
        text(toast.left() + 16, toast.center().y(), status, 14, ink, 550, toast.width() - 32);
    }
}
void Viewer::headerBar() {
    g->fillRect(0, 0, width(), 59, panel);
    for (int k = 2; k >= 0; k--) {
        QPolygonF shape;
        double y = 22 + k * 7;
        shape << QPointF(19, y) << QPointF(34, y - 8) << QPointF(49, y) << QPointF(34, y + 8);
        g->setBrush(tone(k));
        g->setPen(QPen(panel, 1.7));
        g->drawPolygon(shape);
    }
    text(63, 29, "AXIOM", 20, ink, 800);
    line({151, 16}, {151, 43}, border);
    text(171, 29, atOrigin ? "Истоки" : driving ? "Сдвиг" : "Слои H₂", 18, ink, 700);
    if (atOrigin)
        traceHeader();
    else if (driving)
        driveHeader();
    else {
        const QStringList info{
            "Гексагональная укладка без внешнего поля", "Кубическая укладка с полем при выдержке",
            "Без поля и без коллективных сдвигов", "Гексагональная укладка с полем при выдержке"};
        for (int k = 0; k < int(dirs.size()); k++) {
            QRect r(k == 3 ? 541 : 276 + k * 72, 12, k >= 2 ? 111 : 65, 35);
            button(r, examples[k], [this, k] { example(k); }, info[k], k == preset);
        }
        int w = width() - 18;
        bool res = timeline && !timeline->complete && preset < 0;
        int a = w - 403;
        if (a > 792 && timeline) {
            dot({674., 29.}, 4, active() ? gold : accent);
            text(686, 29,
                 active()             ? "Вычисление"
                 : timeline->complete ? "Готово"
                                      : "Пауза",
                 13, active() ? gold : accent, 600, a - 699);
        }
        if (active()) {
            button(
                {a, 12, 130, 35}, follow ? "К расчёту  ●" : "К расчёту",
                [this] {
                    if (timeline && timeline->latest >= 0) {
                        choose(timeline->latest);
                    }
                    follow = true;
                },
                "Следить за последним вычисленным кадром", follow, 13);
        } else if (res) {
            button(
                {a, 12, 130, 35}, "Продолжить", [this] { start({"--resume"}, qpath(current)); },
                "Продолжить до 4,2 K", true);
        } else if (timeline && timeline->complete) {
            const bool busy = exporter.state() != QProcess::NotRunning;
            button({a, 12, 130, 35}, busy ? "Сохранение…" : "Сцена 3D   ▾",
                   busy ? Handler{} : Handler([this] { sceneMenu(); }),
                   "Нагрев, игра в Godot или экспорт GLB   [Ctrl+T, Ctrl+G, Ctrl+E]", false, 14);
        }
        button({w - 267, 12, 122, 35}, "Открыть…", [this] { load(); }, "Выбрать папку с plan.txt");
        if (active())
            button(
                {w - 138, 12, 138, 35}, "Остановить", [this] { stop(); },
                "Сохранить последний завершённый интервал", false, 14, false, rose);
        else
            button(
                {w - 138, 12, 138, 35}, "Новый опыт", [this] { create(); },
                "Выбрать условия и получить другой образец", false, 14, true);
    }
    g->fillRect(0, 59, width(), 47, QColor("#09101b"));
    line({0, 59}, {double(width()), 59}, border);
    line({0, 105}, {double(width()), 105}, border);
    for (int col = 0; col < Stages + 2; col++) {
        int slot = col - 1;
        const bool start = slot < 0, drive = slot == 3;
        const int i = start ? 0 : slot < 3 ? slot : slot - 1;
        int x = col * width() / (Stages + 2), w = (col + 1) * width() / (Stages + 2) - x;
        bool found = timeline && !timeline->page[i].empty();
        bool selected = start ? atOrigin : drive ? driving : !atOrigin && !driving && tab == i;
        if (start)
            found = timeline && !active();
        if (drive)
            found = found && timeline->page[Quench].back().pattern != "------" && !active();
        QRect r(x, 60, w, 45);
        if (found) {
            if (r.contains(hover))
                g->fillRect(r, panel);
            if (selected)
                g->fillRect(x + 10, 103, w - 20, 3, i == Hot ? gold : accent);
            if (start)
                actions.push_back({r, [this] { launchTrace(); }, "От захвата электронов до молекул   [0]"});
            else if (drive)
                actions.push_back({r, [this] { driveEnter(); }, "Приложить силу к слою при 9 К    [M]"});
            else
                actions.push_back(
                    {r, [this, i] { choose(i); }, notes[i] + "    [" + QString::number(i + 1) + "]"});
        }
        auto shade = i == Hot ? gold : accent;
        int pad = width() < 1220 ? 17 : 23;
        dot(QPointF(x + pad, 82), 10.5, selected ? shade : tile);
        text(x + pad, 82,
             start   ? "0"
             : drive ? QString("M")
                     : QString::number(i + 1),
             12,
             selected ? bg
             : found  ? shade
                      : soft,
             700, 25, 1);
        text(x + pad + 16, 82,
             start   ? "Истоки"
             : drive ? QString("Сдвиг")
                     : titles[i],
             width() < 1210 ? 13 : 14,
             selected ? shade
             : found  ? ink
                      : soft,
             600, w - pad - 17);
    }
}
void Viewer::paused() {
    text(width() / 2, height() / 2, active() ? "Подготовка 24 ячеек" : "Нет кадров", 24, ink, 700, 0, 1);
    text(width() / 2, height() / 2 + 44,
         active() ? (fresh ? "192 протона и 192 электрона   ·   " + detail.trimmed().section('\n', -1)
                           : "Переносим координаты и скорости центров масс")
                  : detail.trimmed().section('\n', -1),
         15, dim, 400, width() - 120, 1);
}
void Viewer::paintScene() {
    const auto &s = obs();
    auto r = slices && s.P > 1 ? s.bead : s.r;
    auto layer = analyze(s.L, s.r);
    const bool code = layer.pattern != "------";
    Lattice geometry(s.L, r);
    auto axes = [](Vec p) { return Vec{p.x, -p.z, p.y}; };
    Vec span{s.L.x, s.L.z, s.L.y};
    snapshot = {};
    snapshot.c.material = AX_HYDROGEN;
    snapshot.c.box = std::max({s.L.x, s.L.y, s.L.z});
    snapshot.m.spacing = 2.44;
    bool zoom = selection && local;
    auto put = [&](int i, Vec pos) {
        ax_body b{};
        b.position = axes(pos);
        b.id = unsigned(4 * (i + 1));
        if (byLayer && code) {
            int k = layer.pattern[layer.assignment[i]] - 'A';
            b.id += k == 0 ? 0 : k == 1 ? 2 : 1;
        }
        b.dense = geometry.state[i] != Phase::other;
        b.ordered = geometry.state[i] == Phase::fcc;
        if (!snapshot.bodies.empty() && zoom && selection == i + 1)
            return;
        snapshot.bodies.push_back(b);
    };
    lens = camera;
    lens.color = byLayer && code ? Molecule : Order;
    lens.chamber = false;
    if (zoom) {
        const auto v = shell(s.L, r, selection - 1);
        put(selection - 1, {});
        for (int j = 0; j < 12; j++)
            put(v.id[j], v.offset[j]);
        snapshot.c.box = 10.;
        snapshot.m.spacing = std::max(3.1, v.radius);
        lens.radii = float(1.5 / snapshot.m.spacing);
        snapshot.c.box = std::max(10., 2. * norm(v.offset[11]) + 2.);
        for (int i = 1; i < int(snapshot.bodies.size()); ++i)
            for (int j = 1; j < i; j++)
                if ((v.bonds[i - 1] >> (j - 1)) & 1u) {
                    ax_hpair bond{};
                    bond.bound = 1;
                    bond.first = snapshot.bodies[i].id;
                    bond.second = snapshot.bodies[j].id;
                    snapshot.pairs.push_back(bond);
                }
    } else {
        Complex z{};
        if (code)
            for (auto p : s.r)
                z += turn(6 * p.z / s.L.z);
        double dz = code ? (std::arg(z) / (2 * pi) + 2.5) * s.L.z / 6 : 0;
        for (int i = 0; i < count; ++i) {
            if (planeIndex >= 0 && code && layer.assignment[i] != planeIndex)
                continue;
            put(i, image(r[i] - Vec{0, 0, dz}, s.L));
        }
    }
    lens.selected = -1;
    for (const auto &b : snapshot.bodies)
        if (int(b.id / 4) == selection)
            lens.selected = int(b.id);
    renderScene();
    auto screen = [&](Vec p) { return lens.project(vec(p)).toPointF() + scene.topLeft(); };
    if (!zoom) {
        auto corner = [&](int n) {
            return screen(product(span, {n & 1 ? .5 : -.5, n & 2 ? .5 : -.5, n & 4 ? .5 : -.5}));
        };
        for (int i = 0; i < 8; i++)
            for (int k : {1, 2, 4})
                if (!(i & k))
                    line(corner(i), corner(i | k), opacity(soft, 102), 1.1);
    }
    text(22, top + 30,
         zoom                                      ? "12 соседей"
         : tab == Quantum && timeline->plan.driven ? QString("После сдвига")
                                                   : notes[tab],
         19, ink, 700, split - 398);
    text(22, top + 56,
         (zoom ? "Центр № " + QString::number(selection) : "96 молекул") +
             (s.P == 1 ? QString("   ·   классика") : QString("   ·   %1 срезов").arg(s.P)),
         14, dim);
    for (int k = 0; k < 3; k++) {
        QRect b(split - 323 + k * 102, top + 16, 96, 32);
        Handler on = [this, k] {
            if (k == 2)
                slices = !slices;
            else
                byLayer = (k == 0);
            changed();
        };
        if ((!code && k == 0) || (s.P == 1 && k == 2))
            on = {};
        button(b, QStringList{"Слои", "Структура", "Срез 1"}[k], on,
               QStringList{"Цвета по сдвигам A, B и C", "Расположение соседей каждой молекулы",
                           "Первый срез или центроиды путей   [P]"}[k],
               k == 2 ? (slices && s.P > 1) : (k == 0 ? (byLayer && code) : (!byLayer || !code)), 13);
    }
    auto key = [&](int x, QColor color, QString name) {
        dot({double(x), double(bottom - 24)}, 4.8, color);
        text(x + 12, bottom - 24, name, 13, dim, 600);
    };
    if (code && byLayer) {
        for (int k = 0; k < 3; k++)
            key(split - 205 + 64 * k, tone(k), QString(QChar('A' + k)));
    } else {
        key(split - 318, accent, "ГПУ");
        key(split - 233, gold, "ГЦК");
        key(split - 148, blue, "Остальные");
    }
    scaleBar(2.);
    if (tab >= Search && s.index == totals[tab])
        button(
            {22, top + 81, 145, 32},
            awaiting  ? "Расчёт…"
            : pattern ? "К истории"
                      : "Дифракция",
            [this] { diffraction(); }, "Сравнить дифракцию центроидов и срезов   [D]", bool(pattern), 13);
    if (s.P > 1 && s.index == totals[tab])
        button(
            {split - 304, top + 62, 135, 32}, "Путь H₂   ↗", [this] { togglePath(); },
            "Все срезы по одной молекуле и по объёму   [Q]", false, 13);
    if (selection && !active())
        button(
            {22, top + 122, 145, 32}, "Как возникла H₂", [this] { launchTrace(); },
            "Исходная камера выбранной пары    [H]", false, 13);
    if (planeIndex >= 0 && code && !zoom) {
        button(
            {22, top + (selection ? 164 : 124), 134, 30}, "Все слои",
            [this] {
                planeIndex = -1;
                changed();
            },
            "Снять фильтр", true, 13);
    }
    if (selection) {
        button(
            {split - 158, top + 62, 135, 32}, zoom ? "Весь объём" : "12 соседей",
            [this] {
                local = !local;
                changed();
            },
            "Окружение молекулы   [Enter]", local, 13);
    }
    g->restore();
}
void Viewer::inspector() {
    const auto &s = obs();
    auto layer = analyze(s.L, s.r);
    const bool code = layer.pattern != "------", raw = slices && s.P > 1;
    auto r = raw ? s.bead : s.r;
    Lattice geometry(s.L, r);
    int x = split + 21, w = width() - split - 42, y = top;
    int dy = std::clamp((height() - top - 186) / 16, 27, 40);
    g->fillRect(split, top, width() - split, height() - top, panel);
    line({double(split), double(top)}, {double(split), double(height())}, border);
    int y0 = y + 36;
    text(x, y0,
         code          ? kind(layer.pattern)
         : tab == Feed ? "Центры масс"
                       : "Поиск порядка",
         22, ink, 740, w);
    text(x, y0 + 30,
         code         ? "Смещения слоёв по центроидам"
         : tab == Hot ? "Копия исходной ветки при 21 K"
                      : "Проверка расположения в 6 слоях",
         14, dim, 400, w);
    int cell = (w + 6) / 6;
    for (int k = 0; k < 6; k++) {
        QRect b(x + k * cell, y0 + 54, cell - 6, 40);
        if (code) {
            auto col = tone(layer.pattern[k] - 'A');
            rectFill(b, planeIndex == k ? col : opacity(col, b.contains(hover) ? 65 : 25),
                     opacity(col, 125), 6);
            text(b.center().x() + 1, b.center().y() + 1, QString(QChar(layer.pattern[k])), 18,
                 planeIndex == k ? bg : col, 700, 34, 1);
            actions.push_back({b,
                               [this, k] {
                                   planeIndex = planeIndex == k ? -1 : k;
                                   selection = 0;
                                   local = false;
                                   changed();
                               },
                               "Слой " + QString::number(k + 1) + "   ·   " + QString::number(layer.n[k]) +
                                   " молекул. Щелчок скрывает другие слои."});
        } else {
            rectFill(b, tile, border);
            text(b.center().x(), b.center().y(), QString::number(layer.n[k]), 15, dim, 600, 34, 1);
        }
    }
    y = y0 + 124;
    auto rule = [&](int py) { line({double(x), double(py)}, {double(x + w), double(py)}, border); };
    auto row = [&](QString key, QString value, QColor c = ink) {
        text(x, y, key, 14, dim, 400, int(w * .57));
        text(x + w, y, value, 15, c, 650, int(w * .44), 2);
        y += dy;
    };
    text(x, y, raw ? "Окружение на срезе 1" : "Окружение молекул", 15, ink, 650, w);
    y += 24;
    int a = qRound(w * geometry.hcp / 96.), b = qRound(w * geometry.fcc / 96.);
    g->fillRect(x, y, w, 7, blue);
    g->fillRect(x, y, a, 7, accent);
    g->fillRect(x + a, y, b, 7, gold);
    y += 28;
    for (int k = 0; k < 3; k++) {
        int xx = x + (k == 0 ? 0 : k == 1 ? int(w * .30) : int(w * .60));
        dot({double(xx + 4), double(y)}, 4, tone(k == 1 ? 2 : k == 2 ? 1 : 0));
        text(xx + 15, y,
             QStringList{"ГПУ ", "ГЦК ", "Другие "}[k] +
                 QString::number(k == 0   ? geometry.hcp
                                 : k == 1 ? geometry.fcc
                                          : count - geometry.hcp - geometry.fcc),
             13, ink, 560);
    }
    y += 25;
    rule(y);
    y += dy - 6;
    row(tab == Feed ? "Температура" : "Термостат", fmt(s.T) + " K");
    if (tab == Search)
        row("Поле вдоль z", fmt(s.field) + " K", s.field > 0 ? blue : ink);
    else
        row("Концентрация", fmt(count / volume(s.L), 5) + " Å⁻³");
    if (tab >= P12)
        row("Давление извне", "1 атм");
    if (tab == Feed) {
        row("Передано тепла", fmt(s.heat, 3) + " эВ");
        row("Работа сжатия", fmt(s.work, 3) + " эВ");
    } else {
        auto peaks = raw ? scan(s.L, r).front() : Peak{s.normal, s.peak, 0};
        auto n = peaks.h;
        row("Сильный пик", QString("(%1, %2, %3)").arg(n[0]).arg(n[1]).arg(n[2]));
        row(raw ? "Интенсивность" : "Пик центроидов", fmt(peaks.intensity, 3), accent);
    }
    if (y + dy * 3 < height() - 108) {
        rule(y - dy / 2 + 6);
        y += dy / 2 + 7;
        if (selection) {
            const int j = selection - 1;
            const auto &b = timeline->source;
            row(QString("Молекула № %1").arg(selection),
                geometry.state[j] == Phase::hcp   ? "ГПУ"
                : geometry.state[j] == Phase::fcc ? "ГЦК"
                                                  : "Другое",
                gold);
            row("Исходные ядра", QString("%1  ·  %2").arg(b.proton[2 * j]).arg(b.proton[2 * j + 1]));
            row("Метки электронов", QString("%1  ·  %2").arg(b.electron[2 * j]).arg(b.electron[2 * j + 1]));
        } else if (tab == P4 && timeline->complete) {
            const auto &m = timeline->material;
            row("Плотность за серию", fmt(m.density, 2) + " кг/м³");
            row("Модуль сжатия", fmt(m.bulk, 1) + " МПа");
            row("Скорость в «Эхо»", fmt(std::sqrt(1.e6 * m.bulk / m.density), 0) + " м/с", accent);
        } else {
            row("Зерно", QString::number(qulonglong(timeline->plan.seed)));
            row("Амплитуда поля", fmt(timeline->plan.field) + " K");
            if (tab >= Quantum)
                row("Радиус пути", fmt(s.radius, 3) + " Å");
            else if (tab == Quench)
                row("Сдвиги за проход", QString::number(timeline->plan.glide));
            else
                row("Ячейки", "24 × 4 H₂");
        }
    }
    int z = height() - 91;
    rule(z - 11);
    text(x, z + 11,
         selection ? "Esc снимает выбор. Enter покажет соседей." : "Выберите молекулу или включите повтор.",
         13, dim, 400, w);
    button(
        {x, z + 34, (w - 8) / 2, 37}, "Папка опыта",
        [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(qpath(current))); }, qpath(current), false,
        14);
    button({x + (w + 8) / 2, z + 34, (w - 8) / 2, 37}, "Эхо   ↗",
           timeline->complete ? Handler([this] { echo(); }) : Handler{},
           "Игра со свойствами образца при 4,2 K", false, 14, timeline->complete);
}
void Viewer::graph() {
    const auto &frames = timeline->page[tab];
    g->fillRect(0, bottom, split, height() - bottom, panel);
    line({0., double(bottom)}, {double(split), double(bottom)}, border);
    int y = bottom + 30;
    button(
        {20, y - 16, 105, 33}, running ? "Пауза" : "Повтор", [this] { play(); },
        "Воспроизвести записи этапа   [Пробел]", running);
    text(147, y, QString::number(obs().index) + (tab == Feed ? " фс" : " проходов"), 14, ink, 650, 160);
    dot({311., double(y)}, 4, accent);
    text(322, y, "ГПУ", 13, dim, 550);
    dot({383., double(y)}, 4, gold);
    text(394, y, "ГЦК", 13, dim, 550);
    dot({454., double(y)}, 4, blue);
    text(465, y, "Пик", 13, dim, 550);
    button(
        {split - 111, y - 15, 90, 31}, "Вид   F", [this] { reset(); }, "Сбросить вид и выбор", false, 13);
    if (split > 710)
        text(split - 133, y, QString("%1 / %2").arg(frame + 1).arg(sizeHere()), 13, dim, 550, 113, 2);
    chart = {55, bottom + 62, split - 83, height() - bottom - 86};
    auto px = [&](int k) { return chart.x() + chart.width() * double(k) / std::max(1, sizeHere() - 1); };
    auto py = [&](double v) { return chart.y() + chart.height() * (1. - v); };
    for (double v : {0., .5, 1.}) {
        text(36, int(py(v)), fmt(v, int(v == .5)), 12, dim, 500, 40, 2);
        line({double(chart.x()), py(v)}, {double(chart.right()), py(v)}, border);
    }
    for (int j : {2, 1, 0}) {
        QPainterPath path;
        for (int i = 0; i < sizeHere(); ++i) {
            const auto &f = frames[i];
            QPointF p(px(i), py(j == 0 ? f.hcp / 96. : j == 1 ? f.fcc / 96. : f.peak));
            if (!i)
                path.moveTo(p);
            else
                path.lineTo(p);
        }
        auto c = j == 0 ? accent : j == 1 ? gold : blue;
        g->setBrush(Qt::NoBrush);
        g->setPen(QPen(c, j == 2 ? 1.5 : 2.));
        g->drawPath(path);
    }
    line({px(frame), py(1) - 5}, {px(frame), py(0) + 4}, ink, 1.2);
    dot({px(frame), py(obs().peak)}, 4, blue);
    dot({px(frame), py(obs().fcc / 96.)}, 4, gold);
    dot({px(frame), py(obs().hcp / 96.)}, 4, accent);
}
void Viewer::select(int delta) {
    planeIndex = -1;
    selection = selection ? 1 + (selection - 1 + count + delta) % count : (delta < 0 ? count : 1);
    changed();
}
void Viewer::seek(int x) {
    if (atOrigin) {
        traceSeek(x);
        return;
    }
    if (driving) {
        driveSeek(x);
        return;
    }
    const double part = std::clamp((x - chart.left()) / double(chart.width()), 0., 1.);
    if (pattern) {
        pattern->column = std::min(12, int(part * 13.));
        update();
    } else if (!rings.empty()) {
        running = false;
        pathIndex = qRound(part * (ringSize() - 1));
        changed();
    } else if (tab >= 0)
        choose(tab, qRound(part * (sizeHere() - 1)));
}
void Viewer::pick(QPoint pos) {
    if (atOrigin) {
        tracePick(pos);
        return;
    }
    if (driving) {
        drivePick(pos);
        return;
    }
    int id = lens.pick(snapshot, pos - scene.topLeft());
    if (!rings.empty()) {
        if (id <= 0)
            return;
        if (singlePath)
            pathIndex = id / 4 - 1;
        else
            selection = id / 4;
        running = false;
        changed();
        return;
    }
    selection = id > 0 ? id / 4 : 0;
    if (!selection)
        local = false;
    changed();
}
void Viewer::keyPressEvent(QKeyEvent *e) {
    int k = e->key();
    tryDo([&] {
        if (e->modifiers().testFlag(Qt::ControlModifier) &&
            (k == Qt::Key_T || k == Qt::Key_R || k == Qt::Key_D || k == Qt::Key_V)) {
            const Lab next = k == Qt::Key_V   ? Lab::Vacuum
                             : k == Qt::Key_D ? Lab::Pressure
                             : k == Qt::Key_R ? Lab::Response
                                              : Lab::Heat;
            if (!e->isAutoRepeat())
                thermal(k == Qt::Key_V || e->modifiers().testFlag(Qt::ShiftModifier), next);
            return;
        }
        if ((k == Qt::Key_E || k == Qt::Key_G) && e->modifiers().testFlag(Qt::ControlModifier)) {
            if (!e->isAutoRepeat())
                exportScene(k == Qt::Key_G);
            return;
        }
        if (atOrigin) {
            traceKey(k);
            return;
        }
        if (k == Qt::Key_H || k == Qt::Key_0) {
            launchTrace();
            return;
        }
        if (driving) {
            driveKey(k);
            return;
        }
        if (k == Qt::Key_M) {
            driveEnter();
            return;
        }
        if (k == Qt::Key_O) {
            load();
            return;
        }
        if (k == Qt::Key_N) {
            create();
            return;
        }
        if (k == Qt::Key_S) {
            save();
            return;
        }
        if (!timeline || tab < 0)
            return;
        if (k >= Qt::Key_1 && k <= Qt::Key_8)
            choose(k - Qt::Key_1);
        else if (k == Qt::Key_D)
            diffraction();
        else if (pattern && k == Qt::Key_Escape) {
            pattern.reset();
            changed();
        } else if (pattern && (k == Qt::Key_Left || k == Qt::Key_Right)) {
            cursor(k == Qt::Key_Left ? -1 : 1);
        } else if (pattern && (k == Qt::Key_Up || k == Qt::Key_Down)) {
            int n = int(pattern->lines.size());
            pattern->select((pattern->row + n + (k == Qt::Key_Up ? -1 : 1)) % n);
            update();
        } else if (k == Qt::Key_Space && !pattern)
            play();
        else if (k == Qt::Key_Q)
            togglePath();
        else if (!rings.empty() && k == Qt::Key_Escape)
            togglePath();
        else if (!rings.empty() && (k == Qt::Key_Left || k == Qt::Key_Right)) {
            running = false;
            advancePath(k == Qt::Key_Left ? -1 : 1);
        } else if (!rings.empty() && (k == Qt::Key_Home || k == Qt::Key_End)) {
            running = false;
            pathIndex = k == Qt::Key_Home ? 0 : ringSize() - 1;
            changed();
        } else if (!rings.empty() && (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_P)) {
            singlePath = !singlePath;
            changed();
        } else if (k == Qt::Key_Left)
            choose(tab, std::max(0, frame - 1));
        else if (k == Qt::Key_Right)
            choose(tab, frame + 1);
        else if (k == Qt::Key_Home)
            choose(tab, 0);
        else if (k == Qt::Key_End)
            choose(timeline->latest);
        else if (k == Qt::Key_PageDown)
            select(1);
        else if (k == Qt::Key_PageUp)
            select(-1);
        else if (k == Qt::Key_Escape) {
            local = false;
            selection = 0;
            planeIndex = -1;
            changed();
        } else if (k == Qt::Key_F)
            reset();
        else if (k == Qt::Key_P && obs().P > 1) {
            slices = !slices;
            changed();
        } else if (k == Qt::Key_C) {
            byLayer = !byLayer;
            changed();
        } else if (k == Qt::Key_G)
            echo();
        else if (k == Qt::Key_Return || k == Qt::Key_Enter) {
            if (!selection)
                select(1);
            local = !local;
            planeIndex = -1;
            changed();
        }
    });
}
void Viewer::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton)
        return;
    previous = down = e->pos();
    for (auto &a : actions)
        if (a.r.contains(down)) {
            auto handler = a.handler;
            tryDo(std::move(handler));
            return;
        }
    if (tab < 0 && !atOrigin)
        return;
    if (chart.adjusted(-10, -8, 10, 8).contains(down)) {
        scrubbing = true;
        seek(down.x());
    } else if (scene.contains(down))
        rotating = true;
}
void Viewer::mouseMoveEvent(QMouseEvent *e) {
    auto d = e->pos() - previous;
    hover = previous = e->pos();
    if (rotating) {
        camera.yaw += d.x() * .46f;
        camera.pitch = std::clamp(camera.pitch + d.y() * .46f, -90.f, 90.f);
        changed();
    } else if (scrubbing)
        seek(hover.x());
    else {
        update();
        for (const auto &a : actions)
            if (a.r.contains(hover)) {
                setCursor(Qt::PointingHandCursor);
                QToolTip::showText(e->globalPosition().toPoint(), a.hint, this, a.r);
                return;
            }
        if (chart.contains(hover) && tab >= 0) {
            setCursor(Qt::CrossCursor);
            QToolTip::showText(e->globalPosition().toPoint(),
                               atOrigin  ? (nuclei ? "Расстояние между выбранными ядрами, Å"
                                                   : "Суммарная энергия испущенных фотонов, эВ")
                               : driving ? "Доли молекул ГПУ и ГЦК, отсчёты по 10 фс"
                               : pattern ? "Нажмите на столбец для измерения сигнала"
                               : rings.empty()
                                   ? "Доли центроидов ГПУ, ГЦК и максимум интенсивности по центроидам"
                                   : "Расстояние от среза до центроида молекулы, Å",
                               this, chart);
        } else {
            QToolTip::hideText();
            setCursor(scene.contains(hover) ? Qt::OpenHandCursor : Qt::ArrowCursor);
        }
    }
}
void Viewer::mouseReleaseEvent(QMouseEvent *e) {
    if (rotating && (e->pos() - down).manhattanLength() < 5 && (tab >= 0 || atOrigin))
        pick(e->pos());
    rotating = scrubbing = false;
}
void Viewer::wheelEvent(QWheelEvent *e) {
    if (scene.contains(e->position().toPoint())) {
        camera.zoom = std::clamp(camera.zoom * std::exp(e->angleDelta().y() * .001f), .48f, 3.8f);
        changed();
    }
}
} // namespace layers
