// Standalone demonstration using only the two public C interfaces.
#include "axiom_cluster.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
namespace fs = std::filesystem;
static void check(int e) {
    if (e != AX_OK)
        throw std::runtime_error(ax_error());
}
template <class T> static T number(const std::string &text) {
    T n{};
    auto [p, ec] = std::from_chars(text.data(), text.data() + text.size(), n);
    if (ec != std::errc{} || p != text.data() + text.size())
        throw std::runtime_error("Bad numeric argument");
    return n;
}
static std::ofstream output(const fs::path &p) {
    std::ofstream f;
    f.exceptions(std::ios::failbit | std::ios::badbit);
    f.open(p);
    f << std::setprecision(14);
    return f;
}
int main(int argc, char **argv) {
    try {
        if (argc < 3 || std::string(argv[1]) == "--help") {
            std::cout << "axiom-ground INPUT.axm|2|3|4 FOLDER [--blocks N] [--population N] [--seed N] "
                         "[--tau 0.0004] [--verify]\n";
            return argc > 1 ? 0 : 2;
        }
        ax_projector c{4, 384, 971, .0004};
        bool verify = false;
        unsigned blocks = 40;
        for (int i = 3; i < argc; i++) {
            std::string arg = argv[i];
            if (arg == "--verify") {
                verify = true;
                continue;
            }
            if (++i == argc)
                throw std::runtime_error("Missing option value");
            if (arg == "--seed")
                c.seed = number<uint64_t>(argv[i]);
            else if (arg == "--population")
                c.population = number<uint32_t>(argv[i]);
            else if (arg == "--tau")
                c.tau = number<double>(argv[i]);
            else if (arg == "--blocks")
                blocks = number<uint32_t>(argv[i]);
            else
                throw std::runtime_error("Unknown flag: " + arg);
        }
        if (!blocks || blocks > 20000)
            throw std::runtime_error("Choose 1..20000 measurement blocks");
        std::string source = argv[1];
        std::unique_ptr<ax_world, decltype(&ax_destroy)> world(nullptr, ax_destroy);
        if (source.size() == 1)
            c.molecules = number<uint32_t>(source);
        else {
            auto length = fs::file_size(source);
            if (length < 120 || length > 120 + 52 * AX_MAX_H)
                throw std::runtime_error("Expected a small hydrogen .axm file");
            std::vector<char> bytes(length);
            std::ifstream input(source, std::ios::binary);
            if (!input.read(bytes.data(), length))
                throw std::runtime_error("Cannot read input");
            ax_config init{};
            check(ax_defaults(AX_HYDROGEN, AX_EMPTY, 0, &init));
            world.reset(ax_create(&init));
            if (!world)
                throw std::runtime_error(ax_error());
            check(ax_restore(world.get(), bytes.data(), bytes.size()));
            check(ax_configuration(world.get(), &init));
            c.molecules = init.count / 2;
        }
        std::unique_ptr<ax_cluster, decltype(&ax_cluster_destroy)> state(ax_cluster_create(&c, world.get()),
                                                                         ax_cluster_destroy);
        if (!state)
            throw std::runtime_error(ax_error());
        ax_estimate e{};
        check(ax_cluster_observe(state.get(), &e));
        fs::path dir = argv[2];
        fs::create_directories(dir);
        auto data = output(dir / "blocks.csv");
        auto poses = output(dir / "poses.xyz");
        data << "molecules,population,seed,tau_invK,block,measured,energy_K,mean_K,block_sem_K,acceptance,"
                "projected,mean_distance_A\n";
        if (world)
            for (unsigned i = 0; i < c.molecules; ++i)
                std::cout << "H2 " << i + 1 << " = H " << e.proton[2 * i] << " + H " << e.proton[2 * i + 1]
                          << "\n";
        while (e.measured < blocks) {
            auto pictures = e.snapshots;
            check(ax_cluster_run(state.get(), 1));
            check(ax_cluster_observe(state.get(), &e));
            data << c.molecules << ',' << c.population << ',' << c.seed << ',' << c.tau << ',' << e.blocks
                 << ',' << e.measured << ',' << e.block_K << ',' << e.mean_K << ',' << e.sem_K << ','
                 << e.accepted << ',' << e.snapshots << ',' << e.mean_distance << '\n';
            if (pictures == e.snapshots)
                continue;
            poses << c.molecules
                  << "\nProperties=species:S:1:pos:R:3:protons:I:2 role=para-H2_centres sample=" << e.blocks
                  << "\n";
            for (unsigned k = 0; k < c.molecules; ++k) {
                auto p = e.example.centre[k];
                poses << "X " << p.x << ' ' << p.y << ' ' << p.z << ' ' << e.proton[2 * k] << ' '
                      << e.proton[2 * k + 1] << '\n';
            }
        }
        data.close();
        poses.close();
        auto hist = output(dir / "separation.csv");
        hist << "left_A,right_A,probability\n";
        double values[AX_DISTANCE_BINS];
        check(ax_cluster_distances(state.get(), values, AX_DISTANCE_BINS));
        for (int i = 0; i < AX_DISTANCE_BINS; i++) {
            hist << .1 * i << ',';
            if (i + 1 < AX_DISTANCE_BINS)
                hist << .1 * (i + 1);
            hist << ',' << values[i] << '\n';
        }
        hist.close();
        double ed = 0;
        check(ax_dimer(1, &ed));
        std::cout << std::setprecision(10) << "dimer (radial) " << ed << " K\n"
                  << c.molecules << " para-H2  E/kB=" << e.mean_K << " K   block SEM=" << e.sem_K
                  << " K   projected <r>=" << e.mean_distance << " A    " << e.measured << " blocks\n";
        if (verify) {
            double ref = c.molecules == 2 ? -3.8456 : c.molecules == 3 ? -13.22 : -27.59;
            double tol = c.molecules == 2 ? .003 : c.molecules == 3 ? .22 : .42;
            if (std::abs(e.mean_K - ref) > tol || !e.snapshots || e.accepted < .95 || e.mean_distance < 3 ||
                e.mean_distance > 7)
                throw std::runtime_error("Ground state outside reference interval");
        }
    } catch (const std::exception &e) {
        std::cerr << "axiom-ground: " << e.what() << "\n";
        return 1;
    }
}
