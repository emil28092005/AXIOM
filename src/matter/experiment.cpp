#include "experiment.hpp"
#include "style.hpp"
#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainterPath>
#include <QStandardPaths>
#include <QToolTip>
#include <QUrl>
#include <QUuid>
#include <QWheelEvent>
#include <csignal>
#include <cmath>
#include <numbers>

namespace matter {
namespace {
constexpr int barHeight = 119;
const QStringList titles{"Захват",   "Молекулы", "Кластер", "Охлаждение",
                         "Выдержка", "Давление", "Образец", "Сжатие"};
const QStringList details{"Первые восемь захватов в одной ячейке",
                          "Образование H₂ в первой ячейке",
                          "Основное состояние четырёх H₂",
                          "Охлаждение и проверка порядка при 21 K",
                          "Проверка трёх температур при слабом порядке",
                          "Расширение при одной атмосфере",
                          "Результат и передача в игру",
                          "Движение центров масс из восьми ячеек"};
QJsonObject object(QByteArray data) {
    QJsonParseError error{};
    auto doc = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        throw std::runtime_error("Не удалось прочитать данные опыта");
    return doc.object();
}
QString available() {
    auto docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (docs.isEmpty())
        docs = QDir::homePath();
    return docs + "/AXIOM/" + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss_") +
           QUuid::createUuid().toString(QUuid::Id128).left(5);
}
} // namespace
QString simulationLauncher() {
    return qEnvironmentVariable("AXIOM_RUNNER",
                                QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../run.sh"));
}
QString Experiment::file(const QString &item) const {
    return QDir(root).filePath(item);
}
bool Experiment::active() const {
    return job.state() != QProcess::NotRunning;
}
int Experiment::count() const {
    return tab < 0 ? 0 : int(stages[tab].rows.size());
}
Experiment::Object Experiment::current() const {
    if (frame < 0 || frame >= count())
        return {};
    const auto &r = stages[tab].rows[frame];
    if (tab != 4)
        return r;
    auto b = r["branches"].toArray().at(branch).toObject();
    b["x"] = r["x"];
    b["index"] = r["index"];
    return b;
}
Experiment::Experiment(QString directory, bool live, QString from) {
    setMinimumSize(1060, 730);
    resize(1400, 890);
    setMouseTracking(true);
    setWindowTitle("AXIOM   /   Самосборка");
    root = QFileInfo(directory.isEmpty() ? available() : directory).absoluteFilePath();
    connect(&clock, &QTimer::timeout, this, [this] { tick(); });
    job.setProcessChannelMode(QProcess::MergedChannels);
    connect(&job, &QProcess::readyReadStandardOutput, this,
            [this] { log = (log + QString::fromUtf8(job.readAllStandardOutput())).right(8192); });
    connect(&job, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            message = "Не удалось запустить run.sh. Проверьте путь и права.";
        update();
    });
    connect(&job, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        if (!stopping && code) {
            if (code == 2 && log.contains("No confirmed order")) {
                message = "Серия закончилась без подтверждения. Можно продолжить.";
                rounds = std::min(48, rounds + 6);
            } else if (code == 2 && log.contains("Measurements retained")) {
                message = "Условие контроля не выполнено. Данные сохранены.";
            } else {
                message = "Расчёт остановлен. Укажите на строку для подробностей.";
                std::fprintf(stderr, "%s\n", log.toUtf8().constData());
            }
        }
        stopping = false;
        beat = 0;
        tick();
        update();
    });
    if (QFileInfo::exists(root)) {
        if (!QFileInfo::exists(file("plan.json")))
            throw std::runtime_error("Выберите новую папку или папку с plan.json");
        read();
    } else if (live)
        launch(from.isEmpty() ? QStringList{} : QStringList{"--from", from});
    if (live)
        clock.start(45);
}
void Experiment::launch(const QStringList &options) {
    if (active())
        return;
    bool resume = QFileInfo::exists(file("plan.json"));
    QStringList args{"--create", root};
    if (resume) {
        auto path = file("attempts.json");
        QFile f(path);
        if (f.open(QIODevice::ReadOnly) && f.size() < 65536)
            rounds =
                std::min(48, std::max(rounds, int(QJsonDocument::fromJson(f.readAll()).array().size()) + 6));
        args << "--resume" << "--rounds" << QString::number(rounds);
    }
    message.clear();
    log.clear();
    play = false;
    follow = true;
    job.start(simulationLauncher(), args + options);
}
void Experiment::pause() {
    if (!active() || stopping)
        return;
    stopping = true;
    if (job.processId() > 0)
        ::kill(pid_t(job.processId()), SIGINT);
    else
        job.terminate();
    update();
}
Experiment::~Experiment() {
    clock.stop();
    job.disconnect(this);
    if (active()) {
        pause();
        if (!job.waitForFinished(1800)) {
            job.terminate();
            job.waitForFinished(1200);
        }
    }
}
void Experiment::closeEvent(QCloseEvent *e) {
    pause();
    e->accept();
}
void Experiment::external(const QStringList &args) {
    if (!QProcess::startDetached(simulationLauncher(), args))
        message = "Нет доступа к run.sh";
}
void Experiment::select(int chapter, int point) {
    if (chapter < 0 || chapter >= int(stages.size()) || stages[chapter].rows.empty())
        return;
    if (tab != chapter) {
        if (chapter < 3)
            chosen = -1;
        cam = Lens{};
        tab = chapter;
    }
    frame = point < 0 ? count() - 1 : std::clamp(point, 0, count() - 1);
    if (tab == 4 && follow) {
        auto list = stages[tab].rows[frame]["branches"].toArray();
        branch = 1;
        int first = 100000;
        for (int i = 0; i < list.size(); ++i) {
            auto obj = list[i].toObject();
            if (obj["status"] == "confirmed" && obj["first"].toInt() < first) {
                first = obj["first"].toInt();
                branch = i;
            }
        }
    }
    picture = {};
    update();
}
void Experiment::read() {
    QFile plan(file("plan.json"));
    if (seed.isEmpty() && plan.open(QIODevice::ReadOnly)) {
        if (plan.size() > 64000)
            throw std::runtime_error("Недопустимый план опыта");
        auto config = object(plan.readAll());
        seed = QString::number(config["seed"].toVariant().toULongLong());
        if (config["handoff"] == "centres")
            chapters = {0, 1, 2, 7, 3, 4, 5, 6};
        else if (config["handoff"] == "motion") {
            fromMotion = true;
            chapters = {7, 3, 4, 5, 6};
        }
    }
    bool changed = false;
    for (int i : chapters) {
        auto &stage = stages[i];
        QFile f(file(QString("frames/%1.jsonl").arg(i)));
        if (!f.exists() || f.size() == stage.size || !f.open(QIODevice::ReadOnly))
            continue;
        if (f.size() > 16000000)
            throw std::runtime_error("Журнал слишком велик");
        std::vector<Object> rows;
        while (!f.atEnd()) {
            auto line = f.readLine(180000);
            if (!line.endsWith('\n')) {
                if (!f.atEnd())
                    throw std::runtime_error("Слишком длинная запись");
                break;
            }
            if (rows.size() >= 3000)
                throw std::runtime_error("Слишком много записей");
            auto row = object(line);
            if (i == 4) {
                if (row["branches"].toArray().size() != 3)
                    throw std::runtime_error("Неверное число веток");
                while (!rows.empty() && rows.back()["index"].toInt() == row["index"].toInt() &&
                       rows.back()["x"].toInt() >= row["x"].toInt())
                    rows.pop_back();
            }
            rows.push_back(row);
        }
        if (rows.empty())
            continue;
        stage.size = f.pos();
        stage.rows = std::move(rows);
        changed = true;
    }
    if (changed) {
        for (int i : chapters)
            if (!stages[i].rows.empty())
                latest = i;
        if (follow)
            select(latest);
        else if (tab >= 0)
            select(tab, frame);
    }
}
void Experiment::tick() {
    try {
        if (!beat || (latest != 6 && beat % 6 == 0))
            read();
        ++beat;
        constexpr int stride[] = {9, 1, 3, 3, 4, 1, 1, 1};
        if (play && count() > 0 && beat % stride[tab] == 0) {
            if (frame + 1 >= count()) {
                play = false;
                update();
            } else
                select(tab, frame + 1);
        }
        if (frame < 0 || tab < 0)
            update();
    } catch (const std::exception &err) {
        message = QString::fromUtf8(err.what());
        clock.stop();
        update();
    }
}
void Experiment::seek(int x) {
    if (count() < 2)
        return;
    play = follow = false;
    select(tab, qRound(std::clamp(double(x - chart.x()) / chart.width(), 0., 1.) * (count() - 1)));
}
void Experiment::parents() {
    if (hasSample)
        return;
    for (const auto &path : {"origin/crystal.axq", "input.axq", "material/crystal.axq"}) {
        QFile f(file(path));
        if (!QFileInfo(f).isFile() || f.size() > 604 + 768 * AX_MAX_BEADS || !f.open(QIODevice::ReadOnly))
            continue;
        auto raw = f.readAll();
        std::unique_ptr<ax_cryo, decltype(&ax_cryo_destroy)> state(
            ax_cryo_load(raw.constData(), size_t(raw.size())), ax_cryo_destroy);
        if (!state)
            throw std::runtime_error("Не удалось восстановить историю молекул");
        check(ax_cryo_observe(state.get(), &inventory));
        hasSample = true;
        hasSource = recoverSources(file("origin/feed"), inventory, cells);
        break;
    }
}
QString Experiment::solidPath() const {
    for (const auto &candidate :
         {"material/expanded.axq", "material/crystal.axq", "origin/crystal.axq", "input.axq"})
        if (QFileInfo::exists(file(candidate)))
            return file(candidate);
    return {};
}
void Experiment::inspect(int id) {
    if (tab < 3 || id > 32)
        return;
    chosen = (id > 0 && chosen != id) ? id : -1;
    picture = {};
    update();
}
void Experiment::openSelected() {
    if (tab >= 3 && chosen > 0 && !solidPath().isEmpty())
        external({"--bond", solidPath(), QString::number(chosen)});
}
void Experiment::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton)
        return;
    press = last = pointer = e->pos();
    for (const auto &item : links)
        if (item.hit.contains(pointer)) {
            auto action = item.call;
            if (action)
                action();
            update();
            return;
        }
    if (chart.adjusted(-4, -6, 4, 10).contains(pointer) && count() > 1) {
        scrub = true;
        seek(pointer.x());
    } else if (tab >= 1 && scene.contains(pointer))
        rotate = true;
}
void Experiment::mouseReleaseEvent(QMouseEvent *e) {
    if (rotate && tab >= 3 && (e->pos() - press).manhattanLength() < 4)
        inspect(picking.pick(visible, e->pos() - scene.topLeft()));
    scrub = rotate = false;
}
void Experiment::leaveEvent(QEvent *) {
    pointer = {-1, -1};
    update();
}
void Experiment::mouseMoveEvent(QMouseEvent *e) {
    pointer = e->pos();
    if (rotate) {
        auto delta = pointer - last;
        last = pointer;
        cam.yaw += delta.x() * .40;
        cam.pitch = std::clamp(cam.pitch + delta.y() * .40f, -89.f, 89.f);
        picture = {};
    } else if (scrub)
        seek(pointer.x());
    bool hover = false;
    for (const auto &item : links)
        if (item.hit.contains(pointer)) {
            hover = bool(item.call);
            if (!item.help.isEmpty())
                QToolTip::showText(e->globalPosition().toPoint(), item.help, this, item.hit);
            break;
        }
    setCursor(hover                              ? Qt::PointingHandCursor
              : scrub || chart.contains(pointer) ? Qt::CrossCursor
              : rotate                           ? Qt::ClosedHandCursor
                                                 : Qt::ArrowCursor);
    update();
}
void Experiment::wheelEvent(QWheelEvent *e) {
    if (tab >= 1 && scene.contains(e->position().toPoint())) {
        cam.zoom = std::clamp(cam.zoom * std::exp(e->angleDelta().y() * .001f), .48f, 3.8f);
        picture = {};
        update();
    }
}
void Experiment::keyPressEvent(QKeyEvent *e) {
    auto key = e->key();
    if (key == Qt::Key_L) {
        external({"--layers"});
    } else if (key == Qt::Key_Escape && chosen > 0) {
        inspect(-1);
    } else if (key == Qt::Key_Enter || key == Qt::Key_Return) {
        openSelected();
    } else if (tab >= 3 && (key == Qt::Key_PageDown || key == Qt::Key_PageUp)) {
        inspect(chosen < 1 ? 1 : 1 + (chosen + (key == Qt::Key_PageUp ? 30 : 0)) % 32);
    } else if (key == Qt::Key_Space && count() > 1) {
        follow = false;
        if (frame + 1 >= count())
            select(tab, 0);
        play = !play;
    } else if (key == Qt::Key_Right || key == Qt::Key_Left || key == Qt::Key_Home) {
        play = follow = false;
        select(tab, key == Qt::Key_Home ? 0 : std::max(0, frame + (key == Qt::Key_Left ? -1 : 1)));
    } else if (key == Qt::Key_End || key == Qt::Key_Escape) {
        play = false;
        follow = true;
        select(latest);
    } else if (key >= Qt::Key_1 && key < Qt::Key_1 + int(chapters.size()) &&
               !stages[chapters[key - Qt::Key_1]].rows.empty()) {
        play = follow = false;
        select(chapters[key - Qt::Key_1]);
    } else if (tab == 6 && key == Qt::Key_P) {
        showPeaks = !showPeaks;
    } else if (key == Qt::Key_F) {
        cam = Lens{};
        picture = {};
    } else if (key == Qt::Key_S) {
        auto path = QFileDialog::getSaveFileName(this, "Сохранить кадр", file("AXIOM.png"), "PNG (*.png)");
        if (!path.isEmpty() && !grab().save(path, "PNG"))
            message = "Не удалось записать PNG";
    }
    update();
}
void Experiment::text(QRect r, const QString &label, int size, QColor color, int weight,
                      Qt::Alignment align) {
    p->setFont(typeface(size, weight));
    p->setPen(color);
    p->drawText(r, align, p->fontMetrics().elidedText(label, Qt::ElideRight, r.width()));
}
void Experiment::rule(int x, int y, int u, int v, QColor c, qreal w) {
    p->setPen(QPen(c, w));
    p->drawLine(x, y, u, v);
}
void Experiment::dot(int x, int y, double r, QColor c) {
    p->setPen(Qt::NoPen);
    p->setBrush(c);
    p->drawEllipse(QPointF(x, y), r, r);
}
void Experiment::button(QRect r, const QString &label, Handler call, QString hint, int style) {
    bool over = call && r.contains(pointer);
    auto fill = style == 2 ? accent : style == 1 ? matter::active : tile;
    p->setBrush(!call ? opacity(tile, 115) : over ? fill.lighter(124) : fill);
    p->setPen(QPen(!call        ? border
                   : over       ? accent
                   : style == 1 ? opacity(accent, 132)
                   : style == 2 ? accent
                                : border,
                   1));
    p->drawRoundedRect(r, 8, 8);
    text(r.adjusted(6, 0, -6, 0), label, 14,
         !call        ? soft
         : style == 2 ? bg
         : style == 1 ? accent
                      : ink,
         620, Qt::AlignCenter);
    links.push_back({r, std::move(call), hint});
}
void Experiment::bar() {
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
    dot(38, 32, 3.2, accent);
    text({67, 0, 103, 63}, "AXIOM", 21, ink, 740);
    rule(164, 18, 164, 45, border);
    text({185, 0, 159, 63}, "Самосборка", 18, ink, 680);
    const int dx = w - 540;
    text({333, 0, dx - 338, 64}, seed.isEmpty() ? "" : "Зерно " + seed, 13, dim, 480);
    const bool ready = latest == 6;
    bool ok = ready && stages[6].rows.back()["verified"].toBool();
    QString state = active() ? (stopping ? "Остановка" : "Расчёт")
                    : ready  ? (ok ? "Готово" : "Проверка")
                             : "Пауза";
    dot(dx + 5, 32, 4, active() ? gold : ok ? accent : soft);
    text({dx + 18, 0, 96, 63}, state, 14, active() ? gold : ok ? accent : dim, 620);
    if (ready)
        button(
            {w - 426, 14, 123, 36}, "Новый опыт", [this] { external({"--auto"}); },
            "Рассчитать другой образец в новом окне", 1);
    else
        button(
            {w - 426, 14, 123, 36}, active() ? "Остановить" : "Продолжить",
            [this] {
                if (active())
                    pause();
                else
                    launch();
            },
            "Поиск сохраняется каждые 1000 проходов, давление — каждые 100.");
    button(
        {w - 294, 14, 125, 36}, "Открыть…",
        [this] {
            auto dir = QFileDialog::getExistingDirectory(this, "Выберите папку опыта",
                                                         QFileInfo(root).dir().absolutePath());
            if (!dir.isEmpty() && QFileInfo::exists(QDir(dir).filePath("plan.json")))
                external({"--auto", dir});
        },
        "Посмотреть сохранённый расчёт в другом окне");
    button(
        {w - 160, 14, 138, 36}, "Папка опыта   ↗",
        [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(root)); }, root);
    rule(0, 63, w, 63, border);
    int total = int(chapters.size());
    for (int step = 0; step < total; ++step) {
        int i = chapters[step];
        int x = 20 + (w - 40) * step / total, u = 20 + (w - 40) * (step + 1) / total;
        QRect r(x, 66, u - x - 3, 50);
        bool has = !stages[i].rows.empty(), here = i == tab;
        if (has && r.contains(pointer))
            p->fillRect(r, opacity(tile, 160));
        dot(x + 16, 91, 11, here ? accent : has ? tile : opacity(tile, 120));
        text({x + 4, 79, 24, 24}, QString::number(step + 1), 12,
             here  ? bg
             : has ? accent
                   : soft,
             650, Qt::AlignCenter);
        text({x + 36, 67, u - x - 36, 48}, fromMotion && i == 7 ? "Из AXK" : titles[i],
             w < 1110 && total > 7 ? 13
             : w < 1200            ? 14
                                   : 15,
             here  ? accent
             : has ? ink
                   : soft,
             600);
        if (here)
            rule(x, 116, u - 4, 116, accent, 2.4);
        links.push_back({r,
                         has ? Handler([this, i] {
                             follow = false;
                             play = false;
                             select(i);
                         })
                             : Handler{},
                         i == 7 && fromMotion ? "Сохранённое движение, смена объёма и теплообмен"
                         : i == 4 && !has     ? "Выдержка нужна, только если короткий цикл не дал порядка."
                                              : details[i]});
    }
    rule(0, 118, w, 118, border);
}
void Experiment::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    p = &painter;
    p->setRenderHint(QPainter::Antialiasing);
    int w = width(), h = height(), side = std::clamp(w / 4, 336, 404), edge = w - side,
        low = h - std::clamp(h / 4, 191, 254);
    p->fillRect(rect(), bg);
    links.clear();
    chart = {};
    scene = {};
    try {
        bar();
        if (count()) {
            auto frameData = current();
            scene = {0, barHeight, edge, low - barHeight};
            if (!tab)
                spectrum(scene);
            else
                render(scene, frameData);
            graph({0, low, edge, h - low}, frameData);
            panel({edge, barHeight, side, h - barHeight}, frameData);
        } else {
            text({20, h / 2 - 57, w - 40, 47}, "Подготовка расчёта", 28, ink, 740, Qt::AlignCenter);
            text({20, h / 2 - 3, w - 40, 35},
                 active() ? "Подготовка исходного состояния" : "Пока нет записанных кадров", 17, dim, 480,
                 Qt::AlignCenter);
            text({60, h / 2 + 50, w - 120, 33}, root, 14, dim, 480, Qt::AlignCenter);
        }
    } catch (const std::exception &err) {
        message = QString::fromUtf8(err.what());
        play = false;
    }
    if (!message.isEmpty()) {
        QRect a(25, 126, edge - 50, 44);
        p->fillRect(a, QColor("#472a2a"));
        text(a.adjusted(14, 0, -10, 0), message, 14, rose, 600);
        links.push_back({a, {}, log.right(800).toHtmlEscaped()});
    }
    p = nullptr;
}
void Experiment::render(QRect a, const Object &row) {
    int w = a.width(), top = a.top(), bottom = a.bottom();
    bool atoms = tab == 1, cluster = tab == 2;
    if (tab >= 3)
        parents();
    bool labels = (tab == 7 && !fromMotion) || (hasSample && inventory.proton[0]);
    double length = 0;
    Lens lens = cam;
    lens.zoom *= cluster ? 1.12f : .91f;
    lens.pan = {0, .021};
    lens.color = Order;
    lens.chamber = false;
    Snapshot data{};
    if (atoms) {
        auto world = empty();
        auto bytes = QByteArray::fromBase64(row["cell"].toString().toLatin1());
        if (bytes.size() != 536)
            throw std::runtime_error("Данные кадра H повреждены");
        restore(world.get(), bytes);
        data.read(world.get());
        if (data.c.material != AX_HYDROGEN || data.s.count != 8)
            throw std::runtime_error("Неподходящий образец H");
        length = data.c.box;
        lens.radii = 1.36;
    } else {
        length = row["box"].toDouble();
        auto points = row["pos"].toArray();
        if (!(length > 5 && length <= (tab == 7 ? 32 : 24)) || points.size() != (cluster ? 4 : 32))
            throw std::runtime_error("Неверные параметры ячейки");
        data.c.material = AX_HYDROGEN;
        data.c.box = length;
        data.m.spacing = cluster ? 2.54 : 2.06;
        QVector3D centre{};
        for (int i = 0; i < points.size(); ++i) {
            auto pos = points.at(i).toArray();
            if (pos.size() != 3)
                throw std::runtime_error("Неполные координаты");
            for (auto v : pos)
                if (!v.isDouble() || std::abs(v.toDouble()) > 100)
                    throw std::runtime_error("За пределами сцены");
            ax_body b{};
            b.id = i + 1;
            b.dense = 1;
            b.ordered = labels && !cluster && i < 4;
            b.position = {pos.at(0).toDouble(), pos.at(1).toDouble(), pos.at(2).toDouble()};
            centre += vec(b.position);
            data.bodies.push_back(b);
        }
        // Translate the periodic origin of a strong FCC peak, as in the
        // main viewer. This changes neither pair distances nor readings.
        if (!cluster && row["I"].toDouble() > .28) {
            double k = 8 * std::numbers::pi / length;
            for (int j = 0; j < 3; ++j) {
                double re = 0., im = 0.;
                for (auto &b : data.bodies) {
                    double u = vec(b.position)[j] * k;
                    re += std::cos(u);
                    im += std::sin(u);
                }
                double d = std::atan2(-im, -re) / k;
                for (auto &b : data.bodies) {
                    auto v = vec(b.position);
                    v[j] -= d;
                    v[j] -= length * std::nearbyint(v[j] / length);
                    b.position = vec(v);
                }
            }
        }
        data.s.count = uint32_t(points.size());
        if (cluster)
            lens.center = centre / 4;
    }
    QSize res =
        a.size() * std::min(display.gpu.software ? .92 : 1.28, 3050. / std::max(a.width(), a.height()));
    if (tab == 7)
        lens.zoom *= float(length / 14.7);
    lens.selected = tab >= 3 ? chosen : -1;
    lens.set(a.size(), data);
    picking = lens;
    visible = data;
    if (picture.isNull() || picture.size() != res)
        picture = display.draw(res, lens, data);
    p->save();
    p->setClipRect(a);
    p->drawImage(a, picture);
    if (!cluster) {
        auto corner = [&](int i) {
            float d = length * .5;
            return lens.project({i & 1 ? d : -d, i & 2 ? d : -d, i & 4 ? d : -d}).toPointF() + a.topLeft();
        };
        p->setPen(QPen(opacity(soft, 92), 1.2));
        for (int i = 0; i < 8; i++)
            for (int k : {1, 2, 4})
                if (!(i & k))
                    p->drawLine(corner(i), corner(i | k));
    }
    p->restore();
    QString name =
        QStringList{"",           "Атомы водорода", "Четыре H₂",  "Сборка вещества", "Поиск порядка",
                    "Расширение", "Параводород",    "Общий объём"}[tab];
    text({22, top + 14, 280, 34}, name, 23, ink, 710);
    QString detail = atoms      ? "Первая ячейка   ·   8 ядер"
                     : cluster  ? "Одна выборка   ·   J = 0"
                     : tab == 7 ? "32 молекулы   ·   центры масс"
                                : "32 молекулы   ·   центроиды";
    text({22, top + 51, 266, 23}, detail, 14, dim);
    if (tab == 4) {
        for (int i = 0; i < 3; i++) {
            int t = stages[tab].rows[frame]["branches"].toArray().at(i).toObject()["bath"].toInt();
            button(
                {w - 270 + 84 * i, top + 17, 78, 33}, QString::number(t) + " K",
                [this, i] {
                    branch = i;
                    follow = play = false;
                    picture = {};
                },
                "Показать эту ветку", i == branch);
        }
    } else
        button(
            {w - 132, top + 18, 112, 32}, "Вид  ·  F",
            [this] {
                cam = Lens{};
                picture = {};
            },
            "Сбросить угол и масштаб");
    if (tab >= 3 && chosen > 0 && chosen <= 32) {
        int i = 2 * (chosen - 1);
        auto &q = inventory;
        bool numbers = hasSample && q.proton[i];
        int tall = hasSource ? 194 : numbers ? 153 : 90;
        QRect card(18, top + 88, 206, tall);
        p->setPen(QPen(opacity(border, 218), 1.25));
        p->setBrush(opacity(matter::panel, 239));
        p->drawRoundedRect(card, 11, 11);
        int y = card.top() + 8;
        text({32, y, 149, 28}, QString("H₂   /   № %1").arg(chosen), 16, gold, 680);
        button({187, y, 27, 27}, "×", [this] { inspect(-1); }, "Снять выделение");
        y += 32;
        if (numbers) {
            text({32, y, 182, 23}, QString("Ядра   %1 и %2").arg(q.proton[i]).arg(q.proton[i + 1]), 14, ink);
            if (q.electron[i])
                text({32, y + 24, 184, 22},
                     QString("Захваты e⁻   %1 и %2").arg(q.electron[i]).arg(q.electron[i + 1]), 14, ink);
            if (hasSource) {
                auto photon = [&](int k) {
                    return cells[(chosen - 1) / 4].photons[(q.proton[k] - 1) % 8].photon_eV;
                };
                text({32, y + 51, 182, 24}, "Энергии фотонов, эВ", 13, dim, 480);
                text({32, y + 74, 182, 24}, fmt(photon(i), 3) + "    /    " + fmt(photon(i + 1), 3), 15, gold,
                     600);
            }
        }
        button({30, card.bottom() - 43, 181, 33}, "Внутри H₂   ↗",
               solidPath().isEmpty() ? Handler{} : Handler([this] { openSelected(); }),
               "Открыть электронную плотность и распределение расстояния между ядрами   [Enter]", 1);
    }
    int u = 22 + qRound(lens.scale * 2), y = bottom - 22;
    rule(22, y, u, y, dim, 1.8);
    rule(22, y - 4, 22, y + 4, dim);
    rule(u, y - 4, u, y + 4, dim);
    text({22, y - 31, 110, 23}, "2 Å", 13, ink);
    if (tab >= 3 && labels) {
        dot(w - 212, bottom - 27, 4, gold);
        text({w - 200, bottom - 42, 196, 30}, "4 H₂ из первой ячейки", 13, dim);
    } else
        text({w - 260, bottom - 42, 240, 30}, "Мышь   ·   Колесо для масштаба", 12, dim, 500,
             Qt::AlignRight | Qt::AlignVCenter);
}
void Experiment::spectrum(QRect a) {
    int w = a.width(), top = a.top(), bottom = a.bottom();
    text({24, top + 18, w - 46, 38}, "Испущенные фотоны", 24, ink, 740);
    text({24, top + 59, w - 46, 26}, "Первая ячейка   ·   Энергия при захвате электрона протоном", 15, dim);
    const auto &data = stages[0].rows;
    double ceiling = 16;
    for (const auto &r : data)
        ceiling = std::max(ceiling, std::ceil(r["energy"].toDouble() * 2) * .5);
    int left = 138, right = w - 95;
    auto x = [&](double v) { return left + qRound((v - 13.5) / (ceiling - 13.5) * (right - left)); };
    int base = top + 109;
    int h = (bottom - base - 60) / 8;
    for (int i = 14; i <= ceiling && i < 28; ++i) {
        rule(x(i), base - 4, x(i), base + 8 * h, border);
        text({x(i) - 32, base + 8 * h + 3, 64, 26}, QString::number(i), 14, dim, 480, Qt::AlignCenter);
    }
    text({left, base + 8 * h + 27, right - left, 23}, "Энергия фотона, эВ", 14, dim, 500, Qt::AlignCenter);
    for (int i = 0; i < 8; i++) {
        int y = base + h * i + h / 2;
        if (i > frame || i >= count()) {
            text({24, y - 12, 96, 24}, QString("Событие %1").arg(i + 1), 14, soft);
            rule(left, y, right, y, border);
            continue;
        }
        auto r = data[i];
        double e = std::clamp(r["energy"].toDouble(), 13.5, ceiling);
        auto col = i == frame ? gold : accent;
        text({24, y - 12, 106, 24}, QString("p%1   +   e%2").arg(r["p"].toInt()).arg(r["e"].toInt()), 15, col,
             600);
        rule(left, y, x(e), y, col, 2.1);
        dot(x(e), y, 10, opacity(col, 40));
        dot(x(e), y, 4.7, col);
        text({x(e) + 16, y - 13, 78, 26}, fmt(e, 3), 15, col, 640);
    }
}
void Experiment::peaks(QRect r, const QJsonArray &families) {
    int w = r.width(), t = r.top(), z = r.bottom() - 34, top = t + 56;
    text({24, t + 7, 180, 34}, "Интенсивность", 16, ink, 680);
    const bool expanded = families.at(0).toObject()["expanded"].isDouble();
    const QStringList keys{"crystal", "expanded", "heated"};
    const QStringList names{"21 K", "4,2 K", "60 K"};
    const std::array<QColor, 3> cols{accent, gold, blue};
    int left = 185;
    for (int i = 0; i < 3; ++i) {
        if (i == 1 && !expanded)
            continue;
        dot(left, t + 24, 4, cols[i]);
        text({left + 11, t + 7, 66, 34}, names[i], 14, cols[i], 630);
        left += 82;
    }
    double scale = .75;
    for (const auto &star : families)
        for (const auto &key : keys)
            if (star.toObject()[key].toDouble() > .75)
                scale = 1;
    for (int j = 0; j <= 3; ++j) {
        const int y = z - (z - top) * j / 3;
        rule(67, y, w - 24, y, border);
        text({8, y - 11, 49, 22}, fmt(scale * j / 3., 2), 13, dim, 460, Qt::AlignVCenter | Qt::AlignRight);
    }
    for (int j = 0; j < families.size(); ++j) {
        auto f = families.at(j).toObject();
        int a = 67 + (w - 91) * j / families.size();
        int b = 67 + (w - 91) * (j + 1) / families.size();
        QRect hit(a, top - 4, b - a, r.bottom() - top);
        bool over = hit.contains(pointer);
        if (over)
            p->fillRect(hit, opacity(ink, 15));
        const int width = std::clamp((b - a) / 5, 6, 18);
        int x = (a + b - (width + 2) * (expanded ? 3 : 2)) / 2 + 1;
        QString id = "{" + f["hkl"].toString() + "}";
        QString hint = id + (f["allowed"].toInt() ? "   ·   Разрешено в идеальной ГЦК"
                                                  : "   ·   Погасание в идеальной ГЦК");
        for (int i = 0; i < 3; ++i) {
            if (i == 1 && !expanded)
                continue;
            const double value = f[keys[i]].toDouble();
            if (!(value >= 0 && value <= 1.00001))
                throw std::runtime_error("Недопустимая интенсивность");
            hint += "\n" + names[i] + "     " + fmt(value, 5);
            double height = value * (z - top) / scale;
            p->fillRect(QRectF(x, z - height, width, height), cols[i]);
            x += width + 2;
        }
        text({a, z + 2, b - a, 28}, id, 14,
             over                   ? accent
             : f["allowed"].toInt() ? ink
                                    : dim,
             580, Qt::AlignCenter);
        links.push_back({hit, {}, hint});
    }
}
void Experiment::graph(QRect r, const Object &row) {
    p->fillRect(r, matter::panel);
    int w = r.width(), h = r.height(), t = r.top(), z = r.bottom(), x = 24;
    rule(0, t, w, t, border);
    const auto &data = stages[tab].rows;
    if (tab == 6) {
        auto traces = row["traces"].toArray();
        auto stars = row["peaks"].toArray();
        if (stars.size() == 10) {
            auto enabled = showPeaks || traces.size() != 4;
            if (traces.size() == 4)
                button(
                    {w - 231, t + 9, 65, 31}, "Эхо", [this] { showPeaks = false; },
                    "Сигналы трёх датчиков  ·  P", enabled ? 0 : 1);
            button(
                {w - 158, t + 9, 134, 31}, "Пики · Rattle", [this] { showPeaks = true; },
                "По всем срезам и направлениям семейства  ·  P", enabled ? 1 : 0);
            if (enabled) {
                peaks(r, stars);
                return;
            }
        }
        if (traces.size() != 4) {
            text({x, t + 15, w - 2 * x, 30}, "Повторный нагрев до 60 K", 19, ink, 700);
            text({x, t + 62, w - 2 * x, 40}, "Средняя интенсивность {111}   " + fmt(row["hot"].toDouble(), 4),
                 18, gold);
            text({x, t + 107, w - 2 * x, 42}, "Давление и отклик среды в этом запуске не рассчитывались.", 15,
                 dim);
            return;
        }
        auto times = traces.at(0).toArray();
        if (times.size() != 820)
            throw std::runtime_error("Длина записи эха");
        text({x, t + 10, w - 230, 33}, "Отражённый импульс   /   три датчика, Па", 16, ink, 680);

        int height = (h - 82) / 3;
        for (int i = 0; i < 3; i++) {
            int y = t + 46 + height * i + height / 2;
            auto col = std::array<QColor, 3>{accent, gold, blue}[i];
            auto signal = traces.at(i + 1).toArray();
            if (signal.size() != times.size())
                throw std::runtime_error("Данные датчика повреждены");
            double scale = 1.e-10;
            for (auto s : signal)
                scale = std::max(scale, std::abs(s.toDouble()));
            rule(65, y, w - 110, y, border);
            text({x, y - 14, 32, 28}, QString("ABC").mid(i, 1), 16, col, 680);
            text({w - 110, y - 14, 88, 28}, "± " + fmt(scale, 3), 13, col, 600,
                 Qt::AlignVCenter | Qt::AlignRight);
            QPainterPath stroke;
            for (int j = 0; j < signal.size(); j++) {
                double v = y - signal.at(j).toDouble() / scale * height * .43;
                double u = 65. + (w - 175.) * j / (times.size() - 1);
                if (!j)
                    stroke.moveTo(u, v);
                else
                    stroke.lineTo(u, v);
            }
            p->strokePath(stroke, QPen(col, 1.8));
        }
        for (int j = 0; j <= 4; j++)
            text({25 + j * (w - 175) / 4, z - 34, 80, 26}, fmt(times.last().toDouble() * .25 * j), 13, dim,
                 460, Qt::AlignCenter);
        text({w - 78, z - 34, 60, 26}, "мкс", 13, dim);
        return;
    }
    auto name = QStringList{"Атомов H в первой ячейке",
                            "Связанных пар в первой ячейке",
                            "Энергия блока   ·   E/kB, K",
                            "Интенсивность {111}",
                            "Интенсивность {111} за 100 проходов",
                            "Объём, см³/моль",
                            "",
                            "Кинетическая температура, K"}[tab];
    text({x, t + 7, 358, 30}, name, 15, ink, 620);
    QStringList keys{"n", "n", "E", "I", "avgI", "volume", "", "T"};
    int lines = tab == 4 ? 3 : tab == 3 ? 2 : 1;
    auto value = [&](int i, int line) {
        auto r = data[i];
        if (tab == 4)
            return r["branches"].toArray().at(line).toObject()["avgI"].toDouble();
        return r[line ? "Q" : keys[tab]].toDouble();
    };
    double low = 0, high = tab == 0 ? 8. : tab == 1 ? 4. : .8;
    if (tab == 2 || tab == 5 || tab == 7) {
        low = high = value(0, 0);
        for (int i = 1; i < count(); i++) {
            low = std::min(low, value(i, 0));
            high = std::max(high, value(i, 0));
        }
        low = std::floor(low - .04);
        high = std::ceil(high + .04);
    }
    int left = 65, right = w - 26, base = z - 65, top = t + 48;
    chart = {left, top, right - left, base - top};
    auto px = [&](int i) { return left + (right - left) * i / std::max(1, count() - 1); };
    auto py = [&](double v) {
        return base - qRound(std::clamp((v - low) / (high - low), 0., 1.) * (base - top));
    };
    for (double v : {low, (low + high) * .5, high}) {
        rule(left, py(v), right, py(v), border);
        text({4, py(v) - 12, 49, 24}, fmt(v, v == std::round(v) ? 0 : 1), 12, dim, 480,
             Qt::AlignVCenter | Qt::AlignRight);
    }
    if (tab == 7) {
        int previous = left;
        for (int i = 1; i <= count(); ++i)
            if (i == count() || data[i - 1]["stage"] != data[i]["stage"]) {
                int end = px(i - 1);
                QString phase = data[i - 1]["stage"].toString();
                if (end > left && end < right)
                    rule(end, top - 5, end, base, soft);
                if (phase == "compress" || phase == "expand" || phase == "free")
                    p->fillRect(QRect(previous, top, end - previous, base - top),
                                opacity(phase == "free" ? gold : blue, 18));
                previous = end;
            }
        text({w - 360, t + 7, 332, 30}, "Синий · объём      Жёлтый · изоляция", 13, dim, 480,
             Qt::AlignVCenter | Qt::AlignRight);
    }
    for (int k = 0; k < lines; k++) {
        auto col = std::array<QColor, 3>{accent, gold, blue}[k];
        if (tab == 4) {
            int pos = w - 275 + k * 86;
            dot(pos, t + 22, 4, col);
            text({pos + 12, t + 8, 60, 28}, QString::number(29 + 4 * k) + " K", 13, col, 600);
        }
        if (tab == 3) {
            int pos = w - 239 + k * 107;
            dot(pos, t + 22, 4, col);
            text({pos + 12, t + 8, 100, 28}, k ? "Порядок Q₆" : "I {111}", 13, col, 600);
        }
        QPainterPath line;
        for (int i = 0; i < count(); i++) {
            int y = py(value(i, k)), x = px(i);
            if (!i || (tab == 4 && data[i - 1]["index"] != data[i]["index"])) {
                line.moveTo(x, y);
                if (i && !k)
                    rule(x, top, x, base, soft);
            } else {
                if (tab == 0 || tab == 1)
                    line.lineTo(x, py(value(i - 1, k)));
                line.lineTo(x, y);
            }
            if (tab == 0)
                dot(x, y, 3.8, col);
        }
        p->strokePath(line, QPen(col, k == branch && tab == 4 ? 2.45 : 1.55));
        dot(px(frame), py(value(frame, k)), 4, col);
    }
    rule(px(frame), top - 4, px(frame), base + 5, opacity(ink, 165), 1.2);
    button({x, z - 47, 120, 33}, play ? "Пауза" : "▶   Повтор",
           count() > 1 ? Handler([this] {
               follow = false;
               if (frame + 1 >= count())
                   select(tab, 0);
               play = !play;
           })
                       : Handler{},
           "Воспроизведение выбранного этапа   [Пробел]", play ? 1 : 0);
    button(
        {x + 129, z - 47, 148, 33}, active() ? "К расчёту" : "К результату",
        [this] {
            play = false;
            follow = true;
            select(latest);
        },
        "Перейти к последним данным   [End]", follow ? 1 : 0);
    text({w - 360, z - 47, 336, 33}, QString("Кадр %1 / %2     ·     ←    →").arg(frame + 1).arg(count()), 14,
         dim, 530, Qt::AlignVCenter | Qt::AlignRight);
}
void Experiment::panel(QRect a, const Object &r) {
    p->fillRect(a, matter::panel);
    rule(a.x(), a.y(), a.x(), a.bottom(), border);
    int x = a.x() + 22, w = a.width() - 44, y = a.y() + 20, bottom = a.bottom();
    bool tight = a.height() < 665;
    auto val = [&](QString k, int n = 3) { return fmt(r[k].toDouble(), n); };
    auto metric = [&](QString name, QString value, QColor col = ink) {
        int l = w * .54;
        text({x, y, l, 28}, name, 14, dim);
        text({x + l, y, w - l, 28}, value, 15, col, 620, Qt::AlignVCenter | Qt::AlignRight);
        y += tight ? 29 : 33;
    };
    auto sep = [&]() {
        y += 10;
        rule(x, y, x + w, y, border);
        y += 12;
    };
    auto title = [&](QString t, QString sub) {
        text({x, y, w, 42}, t, 26, ink, 740);
        y += 45;
        text({x, y, w, 23}, sub, 14, accent, 600);
        y += 29;
        sep();
    };
    QString note;
    if (tab == 0) {
        title(val("n", 0) + " / 8   атомов H", "Рекомбинация в разреженном газе");
        metric("Время", val("x", 2) + " с");
        metric("Захвачен", "Электрон №" + val("e", 0));
        metric("Ядро", "Протон №" + val("p", 0));
        metric("Фотон", val("energy") + " эВ", gold);
        metric("Длина волны", val("wavelength", 2) + " нм");
        metric("Излучено всего", val("total") + " эВ");
        note = "Время и энергия каждого захвата вычислены для газа при 10 000 K. Номера частиц позволяют "
               "проследить их путь до молекул.";
    } else if (tab == 1) {
        title(val("n", 0) + " / 4   молекулы H₂", "Нейтральный водород");
        metric("Время", val("x", 1) + " фс");
        metric("Температура", val("T", 0) + " K");
        metric("Тепло в ячейку", val("heat") + " эВ", gold);
        metric("Атомов без пары", QString::number(8 - 2 * r["n"].toInt()));
        note = "Четыре пары должны сохраниться на каждом из 5250 шагов после выключения термостата. Если "
               "пара распадается, охлаждение продолжается.";
    } else if (tab == 2) {
        title("4 H₂   /   J = 0", "Свободный кластер при T → 0");
        metric("Блок", val("x", 0));
        metric("После прогрева", val("n", 0));
        metric("Энергия блока", val("E", 2) + " K");
        if (r["n"].toInt()) {
            metric("Среднее E/kB", val("mean", 2) + " K", accent);
            metric("Ошибка среднего", val("error") + " K");
            metric("Расстояние", val("distance") + " Å");
        }
        note = "Здесь показана одна выборка диффузионного Монте-Карло. Для оценки энергии берутся все 40 "
               "блоков после прогрева.";
    } else if (tab == 7) {
        const auto phase = r["stage"].toString();
        QString state = phase == "free"       ? "Изоляция"
                        : phase == "saved"    ? "Загрузка AXK"
                        : phase == "expand"   ? "Расширение"
                        : phase == "compress" ? "Сжатие"
                        : phase == "relax"    ? "Релаксация"
                        : phase == "join"     ? "Снятие перегородок"
                                              : "Теплоотвод";
        title(val("x", 0) + " фс", state + "   ·   32 H₂");
        metric("Сторона куба", val("box", 3) + " Å", blue);
        metric("Температура", val("T", 1) + " K", accent);
        metric("Мин. расстояние", val("closest", 2) + " Å");
        metric("Энергия", val("E", 4) + " эВ");
        metric("Работа", val("work", 4) + " эВ", gold);
        metric("Тепло", val("heat", 4) + " эВ");
        metric("Невязка", fmt(r["drift"].toDouble() * 1e6, 3) + " мкэВ");
        metric("Порядок Q₆", val("Q"));
        note =
            fromMotion
                ? "Координаты и скорости загружены из AXK. Объём меняется при 21 K. Последние 120 фс "
                  "проходят в изоляции."
                : "Центр масс и скорость каждой пары перенесены из исходной ячейки. После 6000 фс термостат "
                  "отключается. Координаты передаются в квантовую модель.";
    } else if (tab >= 3 && tab <= 5) {
        title(val("T", r["T"].toDouble() == 4.2 ? 1 : 0) + " K",
              tab == 5   ? "Внешнее давление   ·   1 атмосфера"
              : tab == 4 ? ("Раунд " + val("index", 0) + "    /    Ветка " + val("bath", 0) + " K")
                         : "Охлаждение при постоянном объёме");
        metric("Проходы", val(tab == 4 ? "sweeps" : "x", 0) + (tab == 5 ? " / 2000" : ""));
        metric("Срезы пути", val("beads", 0));
        metric("Интенсивность {111}", val("I"), accent);
        metric("Порядок Q₆", val("Q"), gold);
        metric("Размытие центра", val("radius") + " Å");
        if (tab == 5)
            metric("Объём за 10 шагов", val("volume") + " см³/моль", blue);
        else
            metric("Сторона куба", val("box") + " Å");
        if (tab == 4) {
            bool held = r["status"] == "confirmed";
            metric("Проверка",
                   held                    ? "Пройдена"
                   : r["status"] == "lost" ? "Сигнал исчез"
                                           : "Поиск",
                   held ? accent : dim);
        } else
            metric("Энергия на H₂", val("E", 2) + " K");
        note = tab == 3   ? "Когда обе средние величины выше 0,35, расчёт проверяет устойчивость ещё 500 "
                            "проходов при 21 K. Иначе начинается поиск с тремя температурами."
               : tab == 4 ? "Каждая линия показывает отдельную выдержку. При появлении сигнала ветка "
                            "проходит две проверки при 21 K. Выберите её температуру над сценой."
                          : "Объём меняется при одной атмосфере. Последние 1000 проходов при 4,2 K дают "
                            "плотность и оценку модуля сжатия для игры «Эхо».";
    } else {
        bool okay = r["verified"].toBool();
        title(okay ? "Образец готов" : "Проверка образца",
              okay ? "Все проверки пройдены" : "Есть отклонения от порогов");
        metric("Температура", val("T", 1) + " K");
        metric("Интенсивность {111}", val("I"), accent);
        metric("Порядок Q₆", val("Q"), gold);
        metric("Среднее {111} · 60 K", val("hot"));
        if (r.contains("volume")) {
            metric("Средний объём", val("volume") + " см³/моль");
            metric("Плотность", val("rho", 2) + " кг/м³");
            metric("Модуль сжатия", val("bulk", 1) + " МПа");
            metric("Скорость в игре", val("speed", 0) + " м/с");
            metric("Ошибка поиска", val("error", 4) + " мм", accent);
        }
        note =
            "«Движение» запускает центры масс с тепловыми скоростями. В «Эхо» передаются плотность и модуль "
            "объёмного сжатия.";
    }
    sep();
    int bar = bottom - 123;
    QRect area(x, y, w, bar - y - 12);
    p->setPen(dim);
    p->setFont(typeface(tight ? 13 : 14));
    if (p->boundingRect(area, Qt::TextWordWrap, note).height() <= area.height())
        p->drawText(area, Qt::TextWordWrap, note);
    const QString ready = file("material/expanded.axq"), cold = file("material/crystal.axq"),
                  sound = file("material/medium.axv"), track = file("origin/hydrogen.axr");
    const QString solid = QFileInfo::exists(ready) ? ready : QFileInfo::exists(cold) ? cold : QString();
    QString source = tab <= 1 && QFileInfo::exists(track) ? track : solid;
    if (source.isEmpty())
        source = QFileInfo::exists(track)               ? track
                 : QFileInfo::exists(file("input.axq")) ? file("input.axq")
                                                        : "";
    rule(x, bar - 3, x + w, bar - 3, border);
    if (tab == 6 && !solid.isEmpty()) {
        int split = (w - 9) * .54;
        button(
            {x, bar + 12, split, 43}, "Лаборатория  ↗", [this, solid] { external({"--open", solid}); },
            "Продолжить расчёт по путям");
        button(
            {x + split + 9, bar + 12, w - split - 9, 43}, "Движение  ↗",
            [this, solid] { external({"--motion", solid}); },
            "Классическая динамика от центроидов с новыми скоростями", 2);
    } else
        button({x, bar + 12, w, 43}, source == track ? "Открыть запись H₂   ↗" : "В лабораторию   ↗",
               !source.isEmpty() ? Handler([this, source] { external({"--open", source}); }) : Handler{},
               "Открыть полное состояние в новом окне", 2);
    int l = (w - 16) * .43;
    int e = (w - 16) * .25;
    button({x, bar + 65, l, 38}, "Дифракция   ↗",
           !solid.isEmpty() ? Handler([this, solid] { external({"--diffraction", solid}); }) : Handler{},
           "Измерить этот образец в игре");
    button({x + l + 8, bar + 65, e, 38}, "Эхо   ↗",
           QFileInfo::exists(sound) ? Handler([this, sound] { external({"--echo", sound}); }) : Handler{},
           "Использовать параметры среды в игре");
    button({x + l + e + 16, bar + 65, w - l - e - 16, 38}, "96 H₂  ↗",
           [this] { external({"--layers"}); }, "Сравнить укладки 96 молекул  ·  L");
}
int Experiment::demo(const QString &dest) {
    int n = 0;
    follow = play = false;
    for (int small = 0; small <= 1; small++) {
        resize(small ? 1060 : 1400, small ? 730 : 890);
        for (int i : chapters) {
            if (stages[i].rows.empty())
                continue;
            select(i);
            if (i == 4)
                branch = 2;
            auto filename = QString("%1/%2%3.png").arg(dest).arg(small ? "small-" : "").arg(i);
            if (!grab().save(filename) || !message.isEmpty())
                throw std::runtime_error(("Не удалось показать опыт. " + message).toStdString());
            ++n;
            if (i == 7) {
                for (int index : {0, count() / 2}) {
                    select(7, index);
                    if (!grab().save(
                            QString("%1/%2merge-%3.png").arg(dest).arg(small ? "small-" : "").arg(index)) ||
                        !message.isEmpty())
                        throw std::runtime_error("Molecular handoff failed");
                }
            }
            if (i == 6) {
                inspect(1);
                if (!grab().save(QString("%1/%2pick.png").arg(dest).arg(small ? "small-" : "")) ||
                    !message.isEmpty())
                    throw std::runtime_error("Molecule selection failed");
                inspect(-1);
                if (current()["peaks"].toArray().size() == 10) {
                    showPeaks = true;
                    if (!grab().save(QString("%1/%2peaks.png").arg(dest).arg(small ? "small-" : "")) ||
                        !message.isEmpty())
                        throw std::runtime_error("Rattle spectrum failed");
                    showPeaks = false;
                }
            }
        }
    }
    std::fprintf(stderr, "Recorded %d Vulkan previews from %s\n", n, root.toUtf8().constData());
    return n && latest == 6 ? 0 : 1;
}
} // namespace matter
