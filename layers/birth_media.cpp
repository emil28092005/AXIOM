#include "viewer.hpp"
#include <QTemporaryDir>
#include <cstdio>

namespace layers {
int Viewer::traceTest(const fs::path &out) {
    bool save = !out.empty();
    if (save)
        require(fs::create_directories(out), "Use a new preview folder");
    resize(1280, 800);
    auto shot = [&](const std::string &tag) {
        auto im = grab().toImage();
        require(!im.isNull() && error.isEmpty(), "Cannot draw the atomic history");
        if (save)
            require(im.save(QString::fromStdString((out / (tag + ".png")).string())),
                    "Snapshot save failed");
    };
    auto key = [&](int code) {
        QKeyEvent e(QEvent::KeyPress, code, Qt::NoModifier);
        QCoreApplication::sendEvent(this, &e);
    };
    require(atOrigin && history && selection == 1 && seen == 8, "Initial capture display");
    pumpTrace(true);
    require(ready() && history->frames.size() == 831 && history->persistent(0) == 16, "Cell 1");
    shot("spectrum");
    resize(1080, 740);
    shot("compact");
    key(Qt::Key_Home);
    require(!seen, "Before capture");
    shot("empty");
    key(Qt::Key_Space);
    int left = 300;
    while (!nuclei && left-- > 0)
        tick();
    key(Qt::Key_Space);
    require(nuclei && !running && !clockAt, "Gas to atoms");
    shot("first");
    resize(1280, 800);
    shot("start");
    key(Qt::Key_B);
    require(clockAt == 16 && history->frames[clockAt].finalPairs[0].bound, "Bond");
    shot("pair");
    key(Qt::Key_End);
    require(clockAt == 830 && history->frames[clockAt].count == 4, "Isolated pairs");
    shot("isolated");
    traceSeek(chart.left());
    require(!clockAt, "Time scrub");
    key(Qt::Key_PageDown);
    require(selection == 2 && nuclei, "Select sibling");
    key(Qt::Key_Return);
    require(!atOrigin && tab == Feed && frame == 0 && selection == 2, "Handoff to compression");
    shot("compression");
    key(Qt::Key_H);
    require(atOrigin && ready() && selection == 2, "Return to source");
    traceSelect(5);
    traceSelect(75);
    for (int k = 0; k < 2 && !ready(); k++)
        pumpTrace(true);
    require(ready() && whichCell == 18 && history->cell == 18 && history->focus(selection) == 2 &&
                history->attempts == 5 && history->persistent(2) == 2507,
            "Pending request changed focus");
    shot("late-uv");
    key(Qt::Key_B);
    require(nuclei && clockAt == 2507, "Late pair");
    shot("late");
    key(Qt::Key_Q);
    require(!atOrigin && selection == 75 && tab == P4 && ringSize() == 256, "Molecule to quantum path");
    shot("p4");
    key(Qt::Key_Escape);
    key(Qt::Key_H);
    key(Qt::Key_Escape);
    require(!atOrigin && selection == 75 && tab == P4, "Close ancestry");
    shot("selected");
    std::cerr << "Two 8-atom chambers, 16 verified captures, 830 and 3310 fs, scrub, delayed switch and "
                 "tracking into 256 slices OK\n";
    return 0;
}
int Viewer::traceFilm() {
    resize(1280, 800);
    int number = 0;
    pumpTrace(true);
    auto play = [&](int seconds, double yaw0, double yaw1, double p0, double p1, auto draw) {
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
    auto hold = [](double) {};
    play(7, 0, 0, 0, 0, [&](double t) { seen = std::min(8, int(t * 9.)); });
    play(3, 0, 0, 0, 0, hold);
    traceSwitch(true);
    play(3, -21, -28, 11, 14, hold);
    play(6, -28, 3, 14, 7, [&](double t) { clockAt = qRound(t * 40); });
    play(6, 3, 44, 7, -6, [&](double t) { clockAt = 40 + qRound(580 * t); });
    play(4, 44, 62, -6, 16, [&](double t) { clockAt = 620 + qRound(210 * t); });
    traceReturn(Feed);
    play(6, -21, -68, 11, 29, [&](double t) { frame = qRound(t * (sizeHere() - 1)); });
    choose(P4);
    play(4, -68, -16, 29, 14, hold);
    togglePath();
    play(6, -16, 60, 14, 3, [&](double t) { pathIndex = qRound(255 * t); });
    launchTrace(75);
    pumpTrace(true);
    play(3, 0, 0, 0, 0, hold);
    traceSwitch(true, 2300);
    play(6, -18, -1, 9, 21, [&](double t) { clockAt = 2300 + qRound(310 * t); });
    traceReturn(P4);
    play(4, -1, 49, 21, -4, [&](double t) { pathIndex = qRound(255 * t); });
    std::cerr << number << " frames at 30 fps\n";
    return 0;
}
} // namespace layers
