#include "experiment.hpp"
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <cstdio>

namespace matter {
// Replay only observed frames. The camera can move continuously, but Monte
// Carlo paths are samples, not physical-time trajectories.
int Experiment::movie() {
    if (latest != 6)
        throw std::runtime_error("Select a finished run for movie export");
    resize(1280, 800);
    play = follow = false;
    const int durations[] = {4, 6, 4, 5, 6, 7, 10, 11};
    int frames = 0;
    for (int chapter : chapters) {
        if (stages[chapter].rows.empty())
            continue;
        select(chapter, 0);
        const int length = 30 * durations[chapter];
        if (tab == 4) {
            // Use the branch chosen by the saved procedure for the last round.
            follow = true;
            select(4);
            follow = false;
        }
        for (int i = 0; i < length; ++i) {
            double t = double(i) / (length - 1);
            int point = std::clamp(int((t - .05) * count() / .84), 0, count() - 1);
            play = tab != 6 && i > 4 && point + 1 < count();
            if (point != frame)
                select(chapter, point);
            if (tab == 6) {
                if (i == 63)
                    inspect(1);
                if (i == 161)
                    inspect(-1);
                showPeaks = i >= 155;
                double u = t * t * (3 - 2 * t);
                cam.yaw = 23 + 100 * u;
                cam.pitch = 14 - 29 * std::sin(u * 3.14159265);
                cam.zoom = 1 + .09 * std::sin(t * 3.14159265);
                picture = {};
            }
            auto shot = grab().toImage().convertToFormat(QImage::Format_RGBA8888);
            if (!message.isEmpty() || shot.size() != size() || shot.bytesPerLine() != 5120)
                throw std::runtime_error("Problem capturing a self-assembly frame");
            size_t bytes = size_t(shot.sizeInBytes());
            if (std::fwrite(shot.constBits(), 1, bytes, stdout) != bytes)
                throw std::runtime_error("Movie pipe closed");
            ++frames;
        }
    }
    std::fprintf(stderr, "%d frames at 30 fps from %s\n", frames, root.toUtf8().constData());
    return 0;
}

// Exercise the same runner, journal refresh, key and mouse events used in
// the interactive window. The optional long run starts at free charges,
// stops during NPT and resumes into the same private directory.
int Experiment::verify(const QString &source, bool full) {
    QTemporaryDir tmp(QDir::tempPath() + "/AXIOM опыт XXXXXX");
    if (!tmp.isValid())
        throw std::runtime_error("Cannot create test directory");
    const auto testDir = tmp.filePath("trial");
    Experiment w(testDir, false);
    w.resize(1110, 750);
    w.show();
    w.clock.start(45);
    bool interrupted = false, resumed = false;
    int seen = 0;
    bool joined = full && QFileInfo::exists(QDir(source).filePath("origin/joined.axq"));
    auto require = [&](bool ok, const char *why) {
        if (!ok) {
            std::fprintf(stderr, "Trial: %s\nLog: %s\n", w.message.toUtf8().constData(),
                         w.log.toUtf8().constData());
            throw std::runtime_error(why);
        }
    };
    auto key = [&](int code) {
        QKeyEvent e(QEvent::KeyPress, code, Qt::NoModifier);
        QApplication::sendEvent(&w, &e);
    };
    auto click = [&](QPoint at) {
        QMouseEvent down(QEvent::MouseButtonPress, at, w.mapToGlobal(at), Qt::LeftButton, Qt::LeftButton,
                         Qt::NoModifier);
        QMouseEvent up(QEvent::MouseButtonRelease, at, w.mapToGlobal(at), Qt::LeftButton, Qt::NoButton,
                       Qt::NoModifier);
        QApplication::sendEvent(&w, &down);
        QApplication::sendEvent(&w, &up);
    };
    if (joined)
        w.launch({"--seed", "65623408"});
    else if (full)
        w.launch({"--seed", "65623408", "--separate"});
    else
        w.launch({"--from", QDir(source).filePath("material/crystal.axq"), "--no-echo"});
    QElapsedTimer timer;
    timer.start();
    while (true) {
        QEventLoop loop;
        QTimer::singleShot(100, &loop, &QEventLoop::quit);
        loop.exec();
        require(timer.elapsed() < (full ? 600000 : 75000), "Acquisition timed out");
        require(w.message.isEmpty(), "Live preview exception");
        for (int i = 0; i < int(w.stages.size()); ++i)
            if (!w.stages[i].rows.empty() && !(seen & (1 << i))) {
                seen |= 1 << i;
                std::fprintf(stderr, "Observed stage %d after %.2f s\n", i, timer.elapsed() * .001);
            }
        if (!w.active()) {
            if (interrupted && !resumed) {
                require(QFileInfo::exists(w.file("pressure.partial")), "Missing pressure recovery point");
                w.grab();
                click({w.width() - 371, 30});
                require(w.active(), "Resume control did not start worker");
                resumed = true;
                continue;
            }
            break;
        }
        if (full && !interrupted && w.latest == 5 && w.count() >= 30 &&
            QFileInfo::exists(w.file("pressure.partial"))) {
            key(Qt::Key_2);
            key(Qt::Key_Home);
            require(w.tab == 1 && w.frame == 0 && !w.follow, "Review while calculating failed");
            key(Qt::Key_End);
            require(w.tab == 5 && w.follow, "Return to live feed failed");
            w.grab();
            click({w.width() - 371, 30});
            require(w.stopping, "Pause control did not stop worker");
            interrupted = true;
        }
    }
    w.clock.stop();
    require(w.latest == 6 && w.tab == 6 && w.current()["verified"].toBool(), "Missing finished sample");
    if (full) {
        require(resumed && seen == (joined ? 0xff : 0b1101111) && w.stages[5].rows.size() == 200,
                "Missing data after restart");
        for (auto name : {"material/expanded.axq", "material/medium.axv", "material/release.csv",
                          "material/heated.axq", "origin/hydrogen.axr"}) {
            QFile produced(w.file(name)), original(QDir(source).filePath(name));
            require(produced.open(QIODevice::ReadOnly) && original.open(QIODevice::ReadOnly) &&
                        produced.readAll() == original.readAll(),
                    "Resumed run differs from reference file");
        }
    }
    auto before = w.grab().toImage();
    key(Qt::Key_PageDown);
    require(w.chosen == 1 && w.grab().toImage() != before, "Molecule selection failed");
    key(Qt::Key_PageUp);
    require(w.chosen == 32, "Molecule index wrap");
    key(Qt::Key_Escape);
    require(w.chosen < 0, "Molecule deselection failed");
    if (full && w.current()["peaks"].toArray().size() == 10) {
        key(Qt::Key_P);
        require(w.showPeaks && w.grab().toImage() != before, "Spectrum toggle failed");
        click({w.scene.right() - 204, w.scene.bottom() + 24});
        require(!w.showPeaks, "Echo toggle failed");
    }
    key(joined ? Qt::Key_5 : Qt::Key_4);
    key(Qt::Key_Home);
    require(w.tab == 3 && w.frame == 0 && !w.play, "Saved cooling frame");
    if (full) {
        key(Qt::Key_Space);
        for (int i = 0; i < 3; i++)
            w.tick();
        require(w.frame == 1 && w.play, "Playback step");
    }
    key(Qt::Key_End);
    require(w.tab == 6 && w.follow && !w.play && w.message.isEmpty(), "Restore after review");
    std::fprintf(stderr, "Live acquisition and replay passed in %.2f s\n", timer.elapsed() * .001);
    return 0;
}
} // namespace matter
