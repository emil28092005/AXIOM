#include "chamber.hpp"
#include <charconv>
#include <iostream>

namespace isobar {
template <class T> T number(const char *arg) {
    auto last = arg + std::strlen(arg);
    T x{};
    auto [end, error] = std::from_chars(arg, last, x);
    require(error == std::errc{} && end == last, "Invalid numeric input");
    return x;
}
void conduct(Run r, const fs::path &input, const fs::path &output, bool watch) {
    const auto table = parents(input);
    require(fs::create_directories(output), "Use a new output directory");
    if (!table.empty())
        atomic(output / "parents.csv", table);
    auto &q = r.chain;
    auto &a = r.conditions;
    std::cout << "AXIOM   NpT   " << a.temperature << " K   " << a.pressure << " MPa   P=" << a.P << "   "
              << q.sweeps << " / " << a.warm + a.production << std::endl;
    r.save(output);
    while (!r.finished()) {
        for (int k = 0; k < 10; k++)
            q.isobaric(a.pressure);
        r.rows.push_back(Reading::measure(q));
        const bool stop = !r.finished() && fs::exists(output / "cancel");
        if (stop || watch || q.sweeps % 100 == 0 || r.finished())
            r.save(output);
        if (stop) {
            r.csv(output);
            atomic(output / "stopped", std::to_string(q.sweeps) + "\n");
            std::cout << "Paused at " << q.sweeps << std::endl;
            return;
        }
        if (q.sweeps % 100 == 0)
            std::cout << q.sweeps << ' ' << volume(q.box.L) << ' ' << q.box.density * massDensity << ' '
                      << r.rows.back().pressure << ' ' << q.limited << std::endl;
    }
    r.csv(output);
    std::cout << r.rows.size() << " frames. Complete.\n";
}
} // namespace isobar
int main(int argc, char **argv) {
    using namespace isobar;
    try {
        const bool watch = argc > 1 && std::string_view(argv[argc - 1]) == "--watch";
        if (watch)
            --argc;
        if (argc == 4 && std::string_view(argv[1]) == "--resume") {
            Checkpoint s;
            s.data = readSmall(argv[2], maxBytes);
            conduct(Run::decode(s), argv[2], argv[3], watch);
        } else if (argc == 9) {
            Conditions a{number<u32>(argv[5]), number<double>(argv[3]), number<double>(argv[4]),
                         number<u64>(argv[8]), number<u32>(argv[6]),    number<u32>(argv[7])};
            conduct(Run::start(argv[1], a), argv[1], argv[2], watch);
        } else {
            std::cerr
                << "axiom-isobar INPUT.axp NEW_DIR T_K pressure_MPa slices warmup sweeps seed [--watch]\n"
                << "axiom-isobar --resume PREVIOUS/isobar.axn NEW_DIR [--watch]\n";
            return argc == 2 && std::string_view(argv[1]) == "--help" ? 0 : 2;
        }
    } catch (const std::exception &e) {
        std::cerr << "NpT: " << e.what() << '\n';
        return 2;
    }
}
