#include "matter/session.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <cmath>
#include <iostream>
using namespace matter;
namespace {
void test(bool ok, const char *msg) {
    if (!ok)
        throw std::runtime_error(msg);
}
void archives() {
    Session a;
    QTemporaryDir tmp;
    test(tmp.isValid(), "working folder");
    for (QString slug : QStringList{"argon", "hydrogen", "water", "ice", "merge", "silicon", "transfer"}) {
        a.openSample(slug);
        test(a.size() >= 90 && a.at().s.count, "Empty trajectory");
        if (slug == "transfer") {
            test(a.now.s.count == 216 && a.now.s.dense <= 18, "Expected a completed game");
            test(a.film.history[0].s.ordered >= 97, "Missing initial crystal");
            bool drop = false;
            for (int i = 0; i < a.size(); i++) {
                a.seek(i);
                auto &s = a.now.s;
                test(s.count == 216 && s.steps % 16 == 0, "Invalid physics tick");
                if (s.ordered <= 21 && s.largest >= 115)
                    drop = true;
                for (uint32_t j = 0; j < s.count; j++)
                    test(a.now.bodies[j].id == j + 1, "Game changed atom IDs");
            }
            test(drop, "Liquid phase absent");
        }
        a.seek(a.size() / 4);
        int start = a.film.index;
        auto initial = a.at().bytes;
        auto cfg = a.now.c;
        auto path = tmp.filePath("опыт с пробелами.axr");
        a.saveFile(path, true, {{"yaw", 25}});
        a.request(11);
        a.finish();
        auto next = a.at().bytes;
        test(next != initial, "simulation stopped");
        a.swap();
        test(a.at().bytes == initial, "branch original lost");
        a.swap();
        test(a.at().bytes == next, "branch edits lost");
        a.load(path);
        test(a.at().bytes == initial && a.film.index == start && a.film.view["yaw"] == 25,
             "recording roundtrip");
        a.step(11);
        test(a.at().bytes == next, "recording continuation");
        a.exportCsv(tmp.filePath("data.csv"));
        a.exportXyz(tmp.filePath("head.xyz"), false);
        a.saveFile(tmp.filePath("state.axm"), false);
        QFile f(path);
        test(f.open(QIODevice::ReadWrite) && f.resize(f.size() - 1), "test setup");
        f.close();
        bool rejected = false;
        try {
            a.load(path);
        } catch (...) {
            rejected = true;
        }
        test(rejected && a.at().bytes == next, "Corrupt history accepted");
        std::cout << slug.toStdString() << " history & branches OK  (" << cfg.count << ")" << std::endl;
    }
}
void lesson(int id) {
    Mission goal;
    Session a;
    goal.begin(id, a);
    auto run = [&](double target, double tau, int frames, int step) {
        a.bath(target, tau);
        for (int i = 0; i < frames && !goal.won; ++i) {
            a.step(step);
            goal.observe(a.now);
            test(goal.progress(a.now) >= 0 && goal.progress(a.now) <= 1, "progress bounds");
        }
    };
    if (id == 0) {
        run(300, 7, 310, 50);
        run(300, 0, 40, 50);
    }
    if (id == 1)
        run(65, 600, 250, 100);
    if (id == 2)
        run(365, 250, 100, 50);
    if (id == 3) {
        run(3000, 125, 75, 100);
        run(300, 125, 75, 100);
    }
    if (id == 4)
        run(34, 400, 1200, 100);
    std::cout << "Challenge " << id + 1 << " at " << a.now.s.time / 1000 << " ps, hold=" << goal.hold
              << " fs, " << (goal.won ? "won" : "unfinished") << std::endl;
    test(goal.won, "Challenge not reachable");
}
} // namespace
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        if (argc == 1)
            archives();
        else
            lesson(std::stoi(argv[1]));
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
