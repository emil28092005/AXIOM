#include "viewer.hpp"
#include <QTemporaryDir>
#include <QDir>
#include <cstdio>

namespace layers {
int Viewer::driveTest(const fs::path &out) {
    bool save = !out.empty();
    if (save)
        require(fs::create_directories(out), "Use a new preview folder");
    resize(1280, 800);
    auto check = [&](const std::string &tag) {
        auto im = grab().toImage();
        require(!im.isNull() && error.isEmpty(), "Cannot draw the driven sample");
        if (save)
            require(im.save(QString::fromStdString((out / (tag + ".png")).string())),
                    "Snapshot save failed");
    };
    auto key = [&](int code) {
        QKeyEvent e(QEvent::KeyPress, code, Qt::NoModifier);
        QCoreApplication::sendEvent(this, &e);
    };
    QTemporaryDir tmp;
    require(tmp.isValid(), "Temporary directory");
    require(driving && rig().last() == 0, "Initial drive");
    auto &run = rig();
    check("before");
    resize(1080, 740);
    check("small");
    resize(1280, 800);
    key(Qt::Key_3);
    require(run.layer == 3, "Layer selection");
    key(Qt::Key_2);
    key(Qt::Key_Return);
    for (int i = 0; i < 53; i++)
        tick();
    key(Qt::Key_Space);
    tick();
    require(!running && run.last() == 53 && run.inFlight(), "Mid-pulse pause");
    check("mid");
    auto dest = fs::path(tmp.path().toStdString());
    success(ax96_save(run.world.get(), (dest / "half.axd").c_str()));
    key(Qt::Key_Space);
    while (running)
        tick();
    auto final = snapshotOf(run.world);
    require(run.last() == 240 && final.hcp == 96 && run.drift < 1.e-5, "HCP recovery");
    check("hcp");
    driveSeek(chart.left());
    require(!run.index, "Seeking");
    key(Qt::Key_End);
    success(ax96_load(run.world.get(), (dest / "half.axd").c_str()));
    run.sync(true);
    key(Qt::Key_Space);
    while (running)
        tick();
    auto after = snapshotOf(run.world);
    require(!std::memcmp(&after, &final, sizeof(after)), "Resume changed drive endpoint");
    success(ax96_branch(run.world.get(), (dest / "child").c_str()));
    auto reopened = attach(dest / "child");
    auto back = snapshotOf(reopened);
    require(!std::memcmp(&back, &final, sizeof(back)), "Branch reload");
    key(Qt::Key_Z);
    require(run.last() == 0, "Undo");
    key(Qt::Key_Left);
    require(run.angle == 150, "Angle");
    key(Qt::Key_Return);
    while (running)
        tick();
    auto cubic = snapshotOf(run.world);
    require(cubic.fcc == 96 && run.drift < 1.e-5, "FCC recovery");
    check("fcc");
    key(Qt::Key_Escape);
    require(!driving, "Drive exit");
    key(Qt::Key_M);
    require(driving && rig().last() == 240, "Return to drive");
    for (int a : {90, 150}) {
        driveDemo(a);
        require(driving && running && rig().index == 0, "Recording load");
        while (running)
            tick();
        auto f = snapshotOf(rig().world);
        require(!std::memcmp(&f, a == 90 ? &final : &cubic, sizeof(f)),
                "Recording differs from new calculation");
        check(std::to_string(a) + "-record");
        choose(timeline->latest);
        check(std::to_string(a) + "-cooled");
        driveEnter();
        key(Qt::Key_Return);
        for (int i = 0; i < 11; ++i)
            tick();
        driveDemo(a);
        require(!running && rig().inFlight() && rig().last() == 251, "Demo discarded a user's changes");
        key(Qt::Key_Z);
    }
    std::cerr << "Both pulses, seek, mid-pulse restore, undo, branch export and drive controls OK\n";
    return 0;
}
int Viewer::driveFilm() {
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
    auto still = [](double) {};
    sequence(4, -16, -41, 11, 30, still);
    for (int angle : {90, 150}) {
        driveDemo(angle);
        require(driving && rig().last() == AX96_TICKS, "Missing force trajectory");
        require(timeline->complete, "Finish the pressure run for each of the two branches");
        running = false;
        sequence(2, -41, -23, 30, 16, still);
        sequence(8, -23, 5, 16, 7, [&](double t) {
            rig().index = qRound(t * AX96_TICKS);
            running = rig().index < AX96_TICKS;
        });
        sequence(3, 5, 30, 7, 18, still);
        choose(P4);
        byLayer = true;
        sequence(4, 30, -21, 18, 11, still);
        diffraction();
        sequence(4, -21, -21, 11, 11, still);
    }
    std::cerr << number << " frames at 30 fps\n";
    return 0;
}
} // namespace layers
