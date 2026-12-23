#pragma once
#include "command.hpp"
#include <memory>
namespace layers {
using Drives = std::unique_ptr<ax96_world, decltype(&ax96_close)>;
inline void success(int code) {
    if (code)
        throw std::runtime_error(ax96_error());
}
inline Drives attach(const fs::path &path, u64 seed = 0) {
    Drives w(ax96_open(path.c_str(), seed), ax96_close);
    if (!w)
        throw std::runtime_error(ax96_error());
    return w;
}
inline ax96_frame snapshotOf(const Drives &w, int frame = -1) {
    ax96_frame result{};
    success(ax96_read(w.get(), frame, &result));
    return result;
}
inline int shift(int argc, char **argv) {
    if (argc == 3 && std::string(argv[2]) == "--help") {
        std::cout << "./AXIOM --shift96 SOURCE OUT LAYER ANGLE [STRENGTH [SEED]]\n"
                     "Слой 1–6. Угол −90, −30, 30, 90, 150 или 210. Жёсткость 1, 2 или 3.\n"
                     "Без SEED продолжается движение или задаётся начальное зерно 42.\n"
                     "Для квантовой выборки выполните ./AXIOM --pack96 OUT --resume\n";
        return 0;
    }
    require(argc >= 6 && argc <= 8, "Справка по запуску   --shift96 --help");
    auto w = attach(argv[2], argc == 8 ? numeric<u64>(argv[7]) : 0);
    success(ax96_push(w.get(), numeric<int>(argv[4]), numeric<int>(argv[5]),
                      argc >= 7 ? numeric<int>(argv[6]) : 3));
    success(ax96_steps(w.get(), AX96_TICKS));
    auto f = snapshotOf(w);
    success(ax96_branch(w.get(), argv[3]));
    std::cout << f.time_fs << " fs   " << f.sequence << "   HCP " << f.hcp << "   FCC " << f.fcc
              << "   work " << f.work_eV << " eV   heat " << f.heat_eV << " eV   residual " << f.drift_eV
              << " eV\n";
    return 0;
}
} // namespace layers
