#pragma once
#include "cell.hpp"
#include <fstream>
#include <filesystem>
#include <sstream>
namespace layers {
namespace fs = std::filesystem;
using Atoms = std::array<unsigned, 2 * count>;
struct Batch {
    Sites r{}, v{};
    Vec L{};
    Atoms proton{}, electron{};
    std::array<u64, 24> seeds{};
};
inline std::vector<uint8_t> readSave(const fs::path &path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    require(bool(in), "Missing cell or molecular save");
    std::streamoff n = in.tellg();
    require(n > 0 && n <= 250000, "Invalid input size");
    std::vector<uint8_t> data(static_cast<size_t>(n));
    in.seekg(0);
    require(bool(in.read(reinterpret_cast<char *>(data.data()), n)), "Truncated save");
    return data;
}
struct Capture {
    double time, energy, nm;
    unsigned p, e;
};
struct CaptureLog {
    u64 gasSeed = 0;
    std::array<Capture, 8> photons{};
    ax_plasma replay(const fs::path &folder, int cell) {
        auto data = readSave(folder / "emission.csv");
        std::istringstream input(std::string(data.begin(), data.end()));
        std::string line;
        std::getline(input, line);
        int seen = 0;
        while (std::getline(input, line)) {
            if (line.empty())
                continue;
            std::replace(line.begin(), line.end(), ',', ' ');
            std::istringstream row(line);
            Capture t{};
            u64 seed;
            int k;
            require(bool(row >> k >> seed >> t.time >> t.p >> t.e >> t.energy >> t.nm) && k >= 0 && k < 8,
                    "Malformed capture journal");
            if (k != cell % 8)
                continue;
            require(seen < 8 && (!seen || gasSeed == seed), "Capture seed changed");
            gasSeed = seed;
            unsigned begin = 8 * k;
            require(t.p > begin && t.p <= begin + 8 && t.e > begin && t.e <= begin + 8,
                    "Wrong capture cell");
            t.p -= begin;
            t.e -= begin;
            photons[seen++] = t;
        }
        require(seen == 8, "Incomplete capture journal");
        ax_plasma gas{};
        gas.total = 8;
        gas.random = gasSeed;
        inventory(gas);
        ax_radiation light{10000., 1.e11, 18., 0.};
        for (auto &row : photons) {
            const auto t = transition(gas, light);
            require(t.emission && t.proton == row.p && t.electron == row.e &&
                        std::abs(gas.time_s - row.time) < 1.e-9 &&
                        std::abs(t.photon_eV - row.energy) < 1.e-10 &&
                        std::abs(t.wavelength_nm - row.nm) < 1.e-10,
                    "Capture replay mismatch");
        }
        return gas;
    }
};

// The 24 AXMs provide the positions and velocities. A direct run obtains
// charge IDs by replaying the emission journals. Older samples can supply
// the same labels via the three periodic AXQs.
inline Batch combine(const std::array<fs::path, 3> &folders, bool direct = false) {
    Batch b;
    double width = 0;
    for (int g = 0; g < 3; g++) {
        const auto origin = folders[g] / "origin";
        const bool replay = direct || !fs::exists(origin / "joined.axq");
        ax_sample q{};
        if (!replay) {
            q = Cryo::load(readSave(origin / "joined.axq")).sample();
            require(q.traced && q.electron[0], "Missing capture history");
        }
        for (int k = 0; k < 8; k++) {
            const int c = 8 * g + k;
            auto w = World::load(readSave(origin / "feed" / (std::to_string(k) + ".axm")));
            require(w.config.boundary == AX_WALLS && between(w.config.box, 5., 8.), "Invalid source cell");
            if (c == 0)
                width = w.config.box;
            require(w.config.box == width, "Incompatible cell widths");
            for (int j = 0; j < c; j++)
                require(b.seeds[j] != w.config.seed, "Repeated source cell");
            b.seeds[c] = w.config.seed;
            ax_plasma gas{};
            if (replay)
                gas = CaptureLog{}.replay(origin / "feed", k);
            auto ids = hydrogenSources(w, replay ? &gas : nullptr);
            Vec offset = Vec{c % 3 - 1., (c / 3) % 2 - .5, c / 6 - 1.5} * (width + 2.4);
            for (int j = 0; j < 8; j++) {
                unsigned p = ids[j];
                const int idx = 8 * c + j, local = 8 * k + j;
                require(replay || q.proton[local] == 8 * k + p, "Inconsistent source labels");
                b.proton[idx] = 8 * c + p;
                b.electron[idx] = replay ? 8 * c + gas.occupant[p - 1] : 64 * g + q.electron[local];
                size_t id = std::find(w.id.begin(), w.id.end(), p) - w.id.begin();
                require(id < w.id.size(), "Missing parent");
                b.r[idx / 2] += w.x[id] * .5;
                b.v[idx / 2] += w.v[id] * .5;
                if (j % 2)
                    b.r[idx / 2] += offset;
            }
        }
    }
    b.L = Vec{3, 2, 4} * (width + 2.4);
    return b;
}

struct Press {
    Cell box;
    Sites r, v, f{};
    double mass = 2 * properties(AX_HYDROGEN).mass * amu;
    double U = 0, work = 0, heat = 0, time = 0;
    explicit Press(const Batch &b) : box(b.L), r(b.r), v(b.v) { forces(); }
    Vec drift() const {
        Vec d{};
        for (auto a : v)
            d += a;
        return d * (1. / count);
    }
    double kinetic(Vec mean = {}) const {
        double k = 0;
        for (auto a : v)
            k += length2(a - mean);
        return k * .5 * mass;
    }
    double temperature() const { return 2 * kinetic(drift()) / (3 * (count - 1) * kb); }
    double balance() const { return kinetic() + U - work - heat; }
    void forces() {
        f.fill({});
        double sum = count * box.tail;
        for (int i = 1; i < count; i++)
            for (int j = 0; j < i; j++) {
                Vec g{};
                double u = box.pair<true>(r[i] - r[j], &g);
                require(u < 1.e10, "Compression caused a molecular overlap");
                sum += u;
                f[i] -= g * kb;
                f[j] += g * kb;
            }
        U = kb * sum;
    }
    void scale(Vec L) {
        Vec ratio = parts(L, box.L);
        for (auto &x : r)
            x = product(ratio, x);
        box = Cell(L);
        double initial = U;
        forces();
        work += U - initial;
    }
    void step(double dt, double T = 0, double tau = 80.) {
        for (int i = 0; i < count; i++) {
            v[i] += f[i] * (dt * .5 / mass);
            r[i] = image(r[i] + v[i] * dt, box.L);
        }
        forces();
        for (int i = 0; i < count; i++)
            v[i] += f[i] * (dt * .5 / mass);
        if (T > 0) {
            Vec d = drift();
            double start = kinetic(), relative = kinetic(d), target = 1.5 * kb * (count - 1) * T;
            require(relative > 1.e-20, "Immobile sample");
            double factor = std::sqrt(1. - std::expm1(-dt / tau) * (target / relative - 1.));
            for (auto &u : v)
                u = d + (u - d) * factor;
            heat += kinetic() - start;
        }
        time += dt;
    }
    template <class Show> void prepare(double density, Show show) {
        const auto L0 = box.L, L1 = dimensions(density);
        show(*this, "feed");
        for (int frame = 1; frame <= 260; frame++) {
            for (int k = 1; k <= 5; k++) {
                if (frame > 20 && frame <= 180) {
                    double x = ((frame - 21) * 5 + k) / 800.;
                    scale(L0 + (L1 - L0) * (x * x * (3 - 2 * x)));
                }
                for (int s = 0; s < 10; s++)
                    step(.5, frame > 240 ? 0 : 60.);
            }
            show(*this, frame <= 20    ? "bath"
                        : frame <= 180 ? "compression"
                        : frame <= 240 ? "relax"
                                       : "free");
        }
    }
};
} // namespace layers
