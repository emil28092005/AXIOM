#pragma once
#include "command.hpp"
#include <memory>

namespace layers {
struct AtomFrame {
    std::array<ax_body, 8> bodies{};
    ax_stats state{};
    std::array<ax_hpair, 4> formed{};
    std::array<ax_hpair, 4> finalPairs{};
    int count = 0;
    bool bath = false;
};
using PairList = std::vector<std::pair<unsigned, unsigned>>;
struct OriginTrace : CaptureLog {
    int cell = 0; // 0..23
    double emitted = 0, isolatedError = 0;
    u64 atomSeed = 0;
    int attempts = 0;
    size_t isolated = 0;
    ax_config config{};
    std::array<unsigned, 8> protons{}, electrons{}; // local, in eventual H2 order
    std::vector<AtomFrame> frames;

    int offset() const { return 8 * cell; }
    int focus(int molecule) const {
        require(molecule >= 4 * cell + 1 && molecule <= 4 * cell + 4, "Wrong origin cell");
        return (molecule - 1) % 4;
    }
    static void ensure(int code) {
        if (code)
            throw std::runtime_error(ax_error());
    }
    static void pairRead(ax_world *w, std::array<ax_hpair, 28> &all, unsigned &n) {
        ensure(ax_pairs(w, all.data(), 28, &n));
        require(n <= 28, "Invalid pair data");
    }
    static PairList bound(ax_world *w) {
        PairList pairs;
        std::array<ax_hpair, 28> all;
        unsigned n = 0;
        pairRead(w, all, n);
        for (unsigned j = 0; j < n; j++)
            if (all[j].bound)
                pairs.push_back({all[j].first, all[j].second});
        return pairs;
    }
    void capture(const fs::path &folder, ax_plasma &gas) {
        gas = replay(folder, cell);
        emitted = gas.radiated_eV;
        for (int j = 0; j < 8; j++) {
            require(protons[j] >= 1 && protons[j] <= 8 && gas.occupant[protons[j] - 1] == electrons[j],
                    "Captured electron differs from recorded parent");
        }
    }
    void store(ax_world *w, bool bath) {
        AtomFrame &a = frames.emplace_back();
        a.bath = bath;
        ensure(ax_observe(w, &a.state));
        ensure(ax_read(w, a.bodies.data(), 8));
        require(a.state.count == 8, "Invalid data in atom frame");
        std::array<ax_hpair, 28> all;
        unsigned n = 0;
        pairRead(w, all, n);
        for (unsigned i = 0; i < n; ++i) {
            if (all[i].bound) {
                require(a.count < 4, "Non-exclusive pairs");
                a.formed[a.count++] = all[i];
            }
        }
        for (int j = 0; j < 4; j++) {
            const unsigned p = protons[2 * j], q = protons[2 * j + 1];
            auto &pair = a.finalPairs[j];
            auto it = std::find_if(all.begin(), all.begin() + n, [&](ax_hpair x) {
                return (x.first == p && x.second == q) || (x.first == q && x.second == p);
            });
            if (it != all.begin() + n)
                pair = *it;
            else {
                // Outside the electronic cutoff there is no measured weight.
                auto pos = [&](unsigned id) -> Vec {
                    for (auto b : a.bodies)
                        if (b.id == id)
                            return b.position;
                    throw std::runtime_error("Missing nucleus");
                };
                pair = {p, q, 0, norm(pos(p) - pos(q)), -1.};
            }
        }
    }
    OriginTrace(const fs::path &root, const Batch &ids, int index, bool withMotion = true) : cell(index) {
        require(cell >= 0 && cell < 24, "Wrong origin cell");
        auto folder = root / "input" / std::to_string(1 + cell / 8) / "origin/feed";
        atomSeed = ids.seeds[cell];
        for (int i = 0; i < 8; i++) {
            protons[i] = ids.proton[offset() + i] - offset();
            electrons[i] = ids.electron[offset() + i] - offset();
        }
        ax_plasma gas{};
        capture(folder, gas);
        if (!withMotion)
            return;
        ensure(ax_defaults(AX_HYDROGEN, AX_CLOUD, 8, &config));
        config.seed = atomSeed;
        config.temperature = 410;
        config.box *= .88;
        std::unique_ptr<ax_world, decltype(&ax_destroy)> world(ax_confine(&gas, &config), &ax_destroy);
        auto w = world.get();
        if (!w)
            throw std::runtime_error(ax_error());
        require(bound(w).empty(), "Cell starts with pairs");
        frames.reserve(1000);
        store(w, true);
        // Same protocol as prepare.py. The new observations are passive.
        for (attempts = 1; attempts <= 16; attempts++) {
            ensure(ax_bath(w, 300, 7));
            for (int j = 0; j < 620; j++) {
                ensure(ax_step(w, 25));
                store(w, true);
            }
            auto group = bound(w);
            if (group.size() != 4)
                continue;
            ensure(ax_bath(w, 300, 0));
            isolated = frames.size() - 1;
            const auto &s = frames.back().state;
            double e = s.kinetic + s.potential;
            isolatedError = 0;
            bool broken = false;
            for (int j = 1; j <= 5250; j++) {
                ensure(ax_step(w, 1));
                if (bound(w) != group) {
                    broken = true;
                    store(w, false);
                    break;
                }
                ax_stats state{};
                ensure(ax_observe(w, &state));
                isolatedError = std::max(isolatedError, std::abs(state.kinetic + state.potential - e));
                if (j % 25 == 0)
                    store(w, false);
            }
            if (!broken)
                break;
        }
        require(attempts <= 16 && frames.back().count == 4, "No four stable pairs");
        for (auto &p : frames.back().finalPairs)
            require(p.bound, "Pair differs from the molecular input");
        std::vector<uint8_t> endpoint(ax_save_size(w));
        ensure(ax_save(w, endpoint.data(), endpoint.size()));
        require(endpoint == readSave(folder / (std::to_string(cell % 8) + ".axm")),
                "Recalculated endpoint differs from the original AXM");
    }
    // First sampled frame of the final uninterrupted run of a pair.
    int persistent(int local) const {
        require(!frames.empty() && local >= 0 && local < 4, "No nuclear frames");
        int begin = int(frames.size()) - 1;
        while (begin > 0 && frames[begin - 1].finalPairs[local].bound)
            --begin;
        return begin;
    }
    void exportCell(const fs::path &out) const {
        require(!frames.empty() && fs::create_directories(out), "Выберите новую папку");
        std::ostringstream capture, log, xyz;
        capture << std::setprecision(17) << "cell,gas_seed,time_s,proton,electron,photon_eV,nm\n";
        for (auto &c : photons)
            capture << cell + 1 << ',' << gasSeed << ',' << c.time << ',' << offset() + c.p << ','
                    << offset() + c.e << ',' << c.energy << ',' << c.nm << '\n';
        log << std::setprecision(17)
            << "cell,seed,time_fs,bath,kinetic_eV,potential_eV,heat_eV,temperature_K,pairs";
        for (int i = 0; i < 4; i++) {
            int n = cell * 4 + i + 1;
            log << ",r" << n << "_A,singlet" << n << ",bound" << n;
        }
        log << '\n';
        xyz << std::setprecision(17);
        for (auto &f : frames) {
            auto &s = f.state;
            log << cell + 1 << ',' << atomSeed << ',' << s.time << ',' << f.bath << ',' << s.kinetic << ','
                << s.potential << ',' << s.heat << ',' << s.temperature << ',' << f.count;
            for (auto &p : f.finalPairs) {
                log << ',' << p.distance << ',';
                if (p.singlet >= 0)
                    log << p.singlet;
                log << ',' << p.bound;
            }
            log << '\n';
            xyz << "8\nProperties=species:S:1:pos:R:3:vel:R:3:proton:I:1:electron:I:1:molecule:I:1 "
                   "pbc=\"F F F\" cell="
                << cell + 1 << " time_fs=" << s.time << '\n';
            for (auto &b : f.bodies) {
                int j = int(std::find(protons.begin(), protons.end(), b.id) - protons.begin());
                require(j >= 0 && j < 8, "Atom label mismatch");
                xyz << "H " << b.position.x << ' ' << b.position.y << ' ' << b.position.z << ' '
                    << b.velocity.x << ' ' << b.velocity.y << ' ' << b.velocity.z << ' ' << offset() + b.id
                    << ' ' << offset() + electrons[j] << ' ' << cell * 4 + 1 + j / 2 << '\n';
            }
        }
        atomic(out / "capture.csv", capture.str());
        atomic(out / "motion.csv", log.str());
        atomic(out / "atoms.xyz", xyz.str());
    }
};
inline int lineage(int argc, char **argv) {
    if (argc == 3 && std::string(argv[2]) == "--help") {
        std::cout << "--origin96 DIR [MOLECULE [NEW_DIRECTORY]]\n"
                     "Проверьте 24 камеры или выберите номер молекулы 1–96.\n"
                     "Необязательный каталог для экспорта в CSV и XYZ.\n";
        return 0;
    }
    require(argc >= 3 && argc <= 5, "--origin96 DIR [MOLECULE [NEW_DIRECTORY]]");
    const auto root = fs::absolute(argv[2]);
    auto b = combine({root / "input/1", root / "input/2", root / "input/3"});
    int id = argc >= 4 ? numeric<int>(argv[3]) : 0;
    require(argc < 4 || (id > 0 && id <= count), "Номер молекулы должен быть от 1 до 96");
    std::cout << "cell,seed,gas_seed,gas_s,emitted_eV,intervals,md_fs,heat_eV,isolated_error_eV"
                 ",frames,molecule,proton_a,electron_a,proton_b,electron_b,observed_since_fs\n"
              << std::setprecision(17);
    for (int k = 0; k < 24; k++) {
        if (id && k != (id - 1) / 4)
            continue;
        OriginTrace t(root, b, k);
        for (int j = 0; j < 4; j++) {
            if (id && k * 4 + j + 1 != id)
                continue;
            auto &f = t.frames.back().state;
            std::cout << k + 1 << ',' << t.atomSeed << ',' << t.gasSeed << ',' << t.photons.back().time
                      << ',' << t.emitted << ',' << t.attempts << ',' << f.time << ',' << f.heat << ','
                      << t.isolatedError << ',' << t.frames.size() << ',' << k * 4 + j + 1 << ','
                      << t.offset() + t.protons[2 * j] << ',' << t.offset() + t.electrons[2 * j] << ','
                      << t.offset() + t.protons[2 * j + 1] << ',' << t.offset() + t.electrons[2 * j + 1]
                      << ',' << t.frames[t.persistent(j)].state.time << std::endl;
        }
        if (argc == 5)
            t.exportCell(argv[4]);
    }
    return 0;
}
} // namespace layers
