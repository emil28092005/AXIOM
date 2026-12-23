#include "viewer.hpp"
#include <QTemporaryDir>
#include <QDir>
#include <QPainter>
#include <QThread>
#include <QElapsedTimer>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QCheckBox>
#include "command.hpp"
namespace layers {
int Viewer::check(const fs::path &out) {
    bool saveFrames = !out.empty();
    if (saveFrames)
        require(fs::create_directories(out), "Use a new preview folder");
    resize(1280, 800);
    auto grabFrame = [&](QString tag) {
        auto im = grab().toImage();
        require(!im.isNull() && error.isEmpty(), "Cannot draw preview");
        if (saveFrames)
            require(im.save(QString::fromStdString(out.string()) + "/" + tag + ".png"),
                    "Error saving preview");
        return im;
    };
    auto key = [&](int code) {
        QKeyEvent e(QEvent::KeyPress, code, Qt::NoModifier);
        QCoreApplication::sendEvent(this, &e);
    };
    auto click = [&](QPoint at) {
        QMouseEvent a(QEvent::MouseButtonPress, at, mapToGlobal(at), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
        QApplication::sendEvent(this, &a);
        QMouseEvent b(QEvent::MouseButtonRelease, at, mapToGlobal(at), Qt::LeftButton, Qt::NoButton,
                      Qt::NoModifier);
        QApplication::sendEvent(this, &b);
    };
    for (int k = 0; k < 4; k++) {
        if (k)
            example(k);
        choose(timeline->latest);
        auto a = grabFrame("sample-" + QString::number(k));
        int countFrames = 0;
        for (auto &rows : timeline->page)
            countFrames += int(rows.size());
        require(countFrames == 674 && timeline->complete && preset == k && tab == P4 &&
                    snapshot.bodies.size() == 96,
                "Incomplete example");
        if (k == 0) {
            require(thermalArgs(false) == QStringList{"--thermal"} &&
                        thermalArgs(true) ==
                            QStringList{"--thermal",
                                        QString::fromStdString(fs::absolute(current / "4K.axp").string())},
                    "Thermal command for a cold sample");
            require(obs().pattern == "ABABAB" && obs().hcp == 93 && obs().fcc == 0,
                    "Unexpected free sample");
            auto point = lens.project(matter::vec(snapshot.bodies[0].position)).toPointF().toPoint() +
                         scene.topLeft();
            click(point);
            require(selection > 0, "Picking a molecule failed");
            require(thermalArgs(false, Lab::Response) == QStringList{"--response"} &&
                        thermalArgs(true, Lab::Response) ==
                            QStringList{"--response",
                                        QString::fromStdString(fs::absolute(current / "4K.axp").string()),
                                        "--molecule", QString::number(selection)},
                    "Hand selected molecule to RPMD");
            require(thermalArgs(true, Lab::Pressure) ==
                            QStringList{"--isobar",
                                        QString::fromStdString(fs::absolute(current / "4K.axp").string()),
                                        "--molecule", QString::number(selection)} &&
                        thermalArgs(true, Lab::Vacuum) ==
                            QStringList{"--vacuum", QString::fromStdString(fs::absolute(current).string()),
                                        "--molecule", QString::number(selection)},
                    "Hand selected molecule to pressure or vacuum");
            key(Qt::Key_Return);
            grabFrame("picked");
            require(snapshot.bodies.size() == 13 && snapshot.pairs.size() >= 12, "Neighbour mode");
            key(Qt::Key_Escape);
            require(!local && !selection, "Cannot leave neighbourhood");
            key(Qt::Key_5);
            require(tab == Hot && obs().hcp == 0 && obs().fcc == 0, "Hot branch");
            require(thermalArgs(true) ==
                        QStringList{"--thermal",
                                    QString::fromStdString(fs::absolute(current / "hot.axp").string())},
                    "Thermal command for a hot sample");
            key(Qt::Key_Space);
            tick();
            require(running && frame == 1 && thermalArgs(true).isEmpty(), "Playback");
            key(Qt::Key_End);
            require(!running && tab == P4, "End of experiment");
            grabFrame("restored");
            click({chart.left(), chart.center().y()});
            require(frame == 0, "Timeline seek");
            key(Qt::Key_End);
        }
        diffraction();
        require(pattern.has_value() && pattern->maxError < 1.e-10, "Missing detector scan");
        grabFrame("peak-" + QString::number(k));
        if (!k) {
            const auto peak = pattern->chosen();
            require(pattern->direction() == Index{4, 2, -3} && between(peak.average, .397, .399),
                    "Hexagonal line");
            key(Qt::Key_Right);
            require(pattern->column == 4, "Scan cursor");
            key(Qt::Key_Down);
            require(pattern->row == 1, "Scan line selection");
            key(Qt::Key_Up);
            resize(1080, 740);
            grabFrame("small-peak");
            resize(1280, 800);
        }
        if (k == 1)
            require(pattern->direction() == Index{4, 2, -2} &&
                        between(pattern->chosen().average, .518, .520),
                    "Cubic line");
        diffraction();
        byLayer = true;
        changed();
        if (!k) {
            if (obs().index == totals[tab] && tab >= Quantum) {
                selection = 1;
                togglePath();
                require(ringSize() == obs().P, "Missing path data");
                key(Qt::Key_Left);
                require(pathIndex == 255, "End of path");
                key(Qt::Key_PageUp);
                require(selection == 96, "Molecule cycle");
                key(Qt::Key_PageDown);
                key(Qt::Key_Right);
                require(selection == 1 && pathIndex == 0, "Path index wrap");
                pathIndex = ringSize() / 3;
                changed();
                grabFrame("ring");
                require(snapshot.bodies.size() == 256 && snapshot.pairs.size() == 256,
                        "Missing beads or links");
                key(Qt::Key_Return);
                grabFrame("plane");
                require(snapshot.bodies.size() == 96, "Imaginary-time slice");
                resize(1080, 740);
                grabFrame("small-ring");
                resize(1280, 800);
                togglePath();
                selection = 0;
            }
            byLayer = false;
            changed();
            grabFrame("structure");
            key(Qt::Key_P);
            require(grabFrame("slice") != a && slices, "Slice display");
            slices = false;
            byLayer = true;
            selection = 1;
            local = true;
            changed();
            grabFrame("neighbours");
            reset();
            planeIndex = 1;
            grabFrame("single");
            planeIndex = -1;
            for (int stage = 0; stage < Stages; stage++)
                if (!timeline->page[stage].empty()) {
                    choose(stage);
                    grabFrame("stage-" + QString::number(stage));
                }
            choose(Feed, 0);
            grabFrame("source");
            choose(timeline->latest);
            resize(1080, 740);
            grabFrame("small");
            resize(1280, 800);
        }
    }
    if (saveFrames) {
        QTimer::singleShot(90, this, [&] {
            auto *form = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!form)
                return;
            form->grab().save(QString::fromStdString((out / "new.png").string()));
            form->reject();
        });
        create();
        require(fs::is_regular_file(out / "new.png"), "Missing setup preview");
    }
    std::cerr << "96 molecules, 4 structures, 2696 frames, diffraction and path controls OK" << std::endl;
    return 0;
}
// Test the real worker and render pipeline.
int Viewer::liveTest() {
    QTemporaryDir tmp(QDir::tempPath() + "/AXIOM камеры XXXXXX");
    require(tmp.isValid(), "Temporary directory");
    const auto path = tmp.filePath("Протон и электрон");
    const auto source = current;
    resize(1160, 790);
    show();
    QElapsedTimer elapsed;
    elapsed.start();
    auto until = [&](auto condition, int ms) {
        auto t = elapsed.elapsed();
        while (!condition()) {
            if (!error.isEmpty() || elapsed.elapsed() - t > ms) {
                std::cerr << error.toStdString() << "  " << detail.toStdString() << std::endl;
                throw std::runtime_error("Worker or rendering timeout");
            }
            QApplication::processEvents(QEventLoop::AllEvents, 20);
            QThread::msleep(12);
        }
    };
    diffraction();
    until([&] { return !awaiting; }, 50000);
    require(pattern && pattern->direction() == Index{4, 2, -3}, "Live detector failed");
    diffraction();
    generate(false, true, path);
    try {
        until([&] { return !active() || tab == Search; }, 240000);
        require(active() && tab == Search, "No live journal");
        stop();
        until([&] { return !active(); }, 15000);
        require(timeline && !timeline->complete && preset < 0, "Missing partial sample");
        start({"--resume", "--classical"}, path);
        until([&] { return !active(); }, 240000);
        tick();
        require(job.exitCode() == 0 && error.isEmpty() && tab == Quench && obs().hcp == 96,
                "Live quench failed");
        for (auto name : {"quench.axp", "search.axp", "glides.csv", "parents.csv"})
            require(readSmall(current / name) == readSmall(source / name), "Replay divergence");
        for (int k = 1; k <= 3; k++) {
            const auto o = fs::path("input") / std::to_string(k) / "origin";
            for (int j = 0; j < 8; j++) {
                const auto f = o / "feed" / (std::to_string(j) + ".axm");
                require(readSave(current / f) == readSave(source / f), "Cell reproduction mismatch");
            }
            for (const auto part : {"joined.axq", "feed/emission.csv"})
                require(readSave(current / o / part) == readSave(source / o / part), "Provenance mismatch");
        }
        auto displayFrame = grab();
        require(!displayFrame.isNull() && error.isEmpty(), "Live rendering");
        std::cerr << "Live 192+192 run interrupted at 48 K and recovered. All cells and classical results "
                     "identical. "
                  << elapsed.elapsed() / 1000. << " s\n";
        close();
        return 0;
    } catch (...) {
        std::cerr << detail.toStdString() << std::endl;
        close();
        throw;
    }
}

int Viewer::movie() {
    require(timeline->complete, "Movie needs full results");
    resize(1280, 800);
    int number = 0;
    auto sequence = [&](int seconds, double yaw0, double yaw1, double p0, double p1, auto draw) {
        const int frames = seconds * 30;
        for (int i = 0; i < frames; i++) {
            double t = double(i) / (frames - 1), u = t * t * (3. - 2 * t);
            draw(t);
            camera.yaw = float(yaw0 + (yaw1 - yaw0) * u);
            camera.pitch = float(p0 + (p1 - p0) * u);
            changed();
            auto shot = grab().toImage().convertToFormat(QImage::Format_RGBA8888);
            require(error.isEmpty() && shot.size() == size() && shot.bytesPerLine() == 5120,
                    "Invalid movie capture");
            size_t bytes = size_t(shot.sizeInBytes());
            require(std::fwrite(shot.constBits(), 1, bytes, stdout) == bytes, "Frame stream closed");
            ++number;
        }
    };
    auto walk = [&](double t) {
        int next = std::clamp(int((t - .05) * sizeHere() / .86), 0, sizeHere() - 1);
        frame = next;
        running = t > .05 && next + 1 < sizeHere();
    };
    auto still = [](double) {};
    // Real observations only. Camera angles can vary between recorded frames.
    choose(Feed, 0);
    sequence(6, -32, -21, 23, 11, walk);
    choose(Search, 0);
    sequence(7, -21, -1, 11, 4, walk);
    choose(Quench, 0);
    sequence(6, -1, 26, 4, 11, walk);
    choose(Quantum, 0);
    sequence(5, 26, 41, 11, 19, walk);
    choose(Hot, 0);
    sequence(5, 41, 61, 19, 28, walk);
    choose(P12, 0);
    sequence(3, 61, 44, 28, 16, walk);
    choose(P6, 0);
    sequence(3, 44, 31, 16, 9, walk);
    choose(P4, 0);
    sequence(6, 31, -21, 9, 11, walk);
    selection = 1;
    local = true;
    sequence(5, -21, 90, 11, 38, still);
    togglePath();
    auto along = [&](double t) {
        pathIndex = std::clamp(int(t * ringSize()), 0, ringSize() - 1);
        running = true;
    };
    sequence(6, 90, 168, 38, -16, along);
    singlePath = false;
    sequence(4, 168, 203, -16, 12, along);
    togglePath();
    diffraction();
    sequence(4, -21, -21, 11, 11, still);
    for (int k = 1; k <= 2; k++) {
        example(k);
        require(pattern.has_value(), "Detector missing");
        sequence(4, -21, -21, 11, 11, still);
    }
    diffraction();
    example(0);
    byLayer = true;
    sequence(6, -21, -67, 11, 26, still);
    std::cerr << number << " frames at 30 fps\n";
    return 0;
}
} // namespace layers
