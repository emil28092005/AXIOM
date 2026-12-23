#include "study.hpp"
#include "control.hpp"
#include "viewer.hpp"
#include <iostream>

int main(int argc, char **argv) {
    try {
        std::string mode = argc > 1 ? argv[1] : "--layers";
        if (mode == "--pack96")
            return layers::cli(argc, argv);
        if (mode == "--origin96")
            return layers::lineage(argc, argv);
        if (mode == "--shift96")
            return layers::shift(argc, argv);
        if (mode == "--study96")
            return layers::repeats(argc, argv);
        if (mode == "--scan96") {
            if (argc != 3 && !(argc == 4 && std::string(argv[3]) == "--adaptive"))
                throw std::runtime_error("--scan96 FILE.axp [--adaptive]");
            QCoreApplication app(argc, argv);
            return layers::scanFile(argv[2], argc == 4);
        }
        bool trace = mode == "--trace96" || mode == "--trace96-test" || mode == "--trace96-demo" ||
                     mode == "--trace96-movie";
        bool drive = mode == "--drive96" || mode == "--drive96-test" || mode == "--drive96-demo" ||
                     mode == "--drive96-movie";
        bool test = mode == "--trace96-test" || mode == "--trace96-demo" || mode == "--drive96-test" ||
                    mode == "--drive96-demo" || mode == "--layers-test" || mode == "--layers-demo";
        bool stream = mode == "--trace96-movie" || mode == "--layers-movie" || mode == "--drive96-movie";
        if ((test || stream || mode == "--layers-live-test") &&
            qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
            qputenv("QT_QPA_PLATFORM", "offscreen");
        if (mode != "--layers" && mode != "--layers-new" && !trace && !drive && !test && !stream &&
            mode != "--layers-live-test")
            throw std::runtime_error("Unknown layers mode");
        QApplication app(argc, argv);
        app.setStyle("Fusion");
        layers::fs::path location;
        if (drive)
            location = layers::samples() / "layers" / "mix";
        if ((mode == "--layers" || mode == "--drive96" || mode == "--trace96") && argc > 2)
            location = argv[2];
        layers::Viewer w(location, !test && !stream);
        if (trace) {
            if (mode == "--trace96-demo" && argc != 3)
                throw std::runtime_error("--trace96-demo DIR");
            int id = mode == "--trace96" && argc >= 4 ? layers::numeric<int>(argv[3]) : 1;
            if (id < 1 || id > 96)
                throw std::runtime_error("Номер молекулы должен быть от 1 до 96");
            w.launchTrace(id);
            if (test)
                return w.traceTest(argc > 2 ? argv[2] : "");
            if (stream)
                return w.traceFilm();
        }
        if (drive) {
            w.launchDrive();
            if (test)
                return w.driveTest(argc > 2 ? argv[2] : "");
            if (stream)
                return w.driveFilm();
        }
        if (test) {
            if (mode == "--layers-demo" && argc < 3)
                throw std::runtime_error("--layers-demo requires a new directory");
            return w.check(argc > 2 ? argv[2] : "");
        }
        if (stream)
            return w.movie();
        if (mode == "--layers-live-test")
            return w.liveTest();
        w.show();
        if (mode == "--layers-new") {
            if (argc != 2 && !(argc == 3 && std::string(argv[2]) == "--configure"))
                throw std::runtime_error("--layers-new [--configure]");
            QTimer::singleShot(0, &w, [&w, configure = argc == 3] { w.generate(configure); });
        }
        return app.exec();
    } catch (const std::exception &e) {
        std::cerr << "AXIOM: " << e.what() << std::endl;
        return 1;
    }
}
