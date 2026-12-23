// Headless integration example, no Qt or Vulkan. All state goes through the C ABI.
#include "axiom.h"
#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
namespace fs = std::filesystem;
using namespace std::string_literals;
static void check(int e) {
    if (e != AX_OK)
        throw std::runtime_error(ax_error());
}
struct Stage {
    double target, tau;
    uint32_t count;
    std::string name;
};
struct Plan {
    std::string label;
    ax_config c;
    std::vector<Stage> stages;
    uint32_t interval;
};
static ax_config config(uint32_t material, uint32_t layout, uint32_t n, uint64_t seed, double t,
                        double scale = 1) {
    ax_config c{};
    check(ax_defaults(material, layout, n, &c));
    c.seed = seed;
    c.temperature = t;
    c.box *= scale;
    return c;
}
static Plan plan(const std::string &name) {
    if (name == "hydrogen" || name == "origin")
        return {name,
                config(AX_HYDROGEN, AX_CLOUD, 8, 1753, 410, .88),
                {{300, 7, 2000, "captured"}, {300, 7, 13500, "paired"}, {300, 0, 5250, "isolated"}},
                25};
    if (name == "argon")
        return {name,
                config(AX_ARGON, AX_CLOUD, 216, 67, 220),
                {{220, 480, 1000, "gas"},
                 {65, 600, 12000, "drop"},
                 {34, 400, 120000, "grain"},
                 {22, 400, 7000, "cold"},
                 {22, 400, 1000, "hold"},
                 {88, 600, 10000, "melt"},
                 {265, 600, 7000, "vapor"}},
                500};
    if (name == "water")
        return {name,
                config(AX_WATER, AX_CLOUD, 256, 73, 750, .72),
                {{750, 160, 400, "hot"},
                 {305, 300, 9000, "drop"},
                 {205, 220, 45000, "cold"},
                 {355, 260, 7500, "warm"},
                 {1090, 260, 4500, "hot-again"}},
                250};
    if (name == "silicon")
        return {name,
                config(AX_SILICON, AX_BULK, 512, 15, 300),
                {{300, 60, 900, "solid"}, {3000, 125, 7500, "melt"}, {300, 100, 4000, "quenched"}},
                100};
    if (name == "merge")
        return {name,
                config(AX_WATER, AX_DROPS, 432, 10, 300),
                {{335, 190, 6500, "joined"}, {275, 500, 5000, "drop"}},
                50};
    if (name == "ice")
        return {name,
                config(AX_WATER, AX_CRYSTAL, 512, 15, 180),
                {{170, 260, 1200, "ice"}, {365, 250, 5000, "melt"}, {1000, 200, 3000, "hot"}},
                100};
    throw std::runtime_error("Unknown experiment: " + name);
}
static std::ofstream create(const fs::path &path) {
    std::ofstream f;
    f.exceptions(std::ios::badbit | std::ios::failbit);
    f.open(path, std::ios::binary);
    f << std::setprecision(14);
    return f;
}
static std::string symbol(uint32_t m) {
    return m == AX_HYDROGEN ? "H" : m == AX_ARGON ? "Ar" : (m == AX_WATER ? "O" : "Si");
}
static void snapshot(ax_world *world, const fs::path &base) {
    std::vector<char> save(ax_save_size(world));
    check(ax_save(world, save.data(), save.size()));
    auto f = create(base.string() + ".axm");
    f.write(save.data(), save.size());
    f.close();
    ax_config c;
    check(ax_configuration(world, &c));
    std::vector<double> rdf(160);
    double max = c.box * .5;
    check(ax_rdf(world, max, rdf.data(), uint32_t(rdf.size())));
    auto g = create(base.string() + "-rdf.csv");
    g << "r_A,g_r\n";
    for (size_t i = 0; i < rdf.size(); i++)
        g << (i + .5) * (max / rdf.size()) << ',' << rdf[i] << '\n';
    g.close();
}
static void output(ax_world *world, std::ostream &out, std::ostream *xyz, ax_stats s) {
    ax_config c;
    check(ax_configuration(world, &c));
    out << s.steps << ',' << s.time << ',' << c.temperature << ',' << c.tau << ',' << s.temperature << ','
        << s.count << ',' << s.kinetic << ',' << s.potential << ',' << s.heat << ',' << s.work << ','
        << s.kinetic + s.potential - s.heat - s.work << ',' << s.pressure_mpa << ',' << s.density_g_cm3 << ','
        << s.coordination << ',' << s.dense << ',' << s.ordered << ',' << s.order << ',' << s.largest << ','
        << s.second << ',' << s.domains << '\n';
    if (!xyz)
        return;
    std::vector<ax_body> bodies(s.count);
    check(ax_read(world, bodies.data(), s.count));
    *xyz << s.count << "\nProperties=species:S:1:pos:R:3:velocity:R:3:id:I:1:dense:I:1:ordered:I:1 "
         << "time_fs=" << s.time << " temperature_K=" << s.temperature << " material=" << c.material
         << (c.material == AX_WATER ? " coarse_grained=mW" : "") << "\n";
    for (auto &b : bodies)
        *xyz << symbol(c.material) << ' ' << b.position.x << ' ' << b.position.y << ' ' << b.position.z << ' '
             << b.velocity.x << ' ' << b.velocity.y << ' ' << b.velocity.z << ' ' << b.id << ' ' << b.dense
             << ' ' << b.ordered << '\n';
}
static bool criterion(const std::string &name, const std::string &stage, const ax_stats &s) {
    if (name == "hydrogen" || name == "origin") {
        if (stage == "start")
            return !s.domains;
        if (stage == "paired" || stage == "isolated")
            return s.domains == 4;
    }
    if (name == "argon") {
        if (stage == "drop" || stage == "melt")
            return s.largest > .45 * s.count && s.ordered < .15 * s.count;
        if (stage == "cold")
            return s.largest > .9 * s.count && s.ordered > .55 * s.count;
        if (stage == "vapor" || stage == "start")
            return s.dense < .1 * s.count;
    }
    if (name == "water" && stage == "drop")
        return s.largest > .8 * s.count;
    if (name == "silicon") {
        if (stage == "solid")
            return s.ordered > .95 * s.count;
        if (stage == "melt" || stage == "quenched")
            return s.ordered < .2 * s.count;
    }
    if (name == "ice" && stage == "melt")
        return s.ordered < .15 * s.count;
    if (name == "merge" && stage == "joined")
        return s.largest > .8 * s.count;
    return true;
}
static ax_world *fromPlasma(const ax_config &cell, const fs::path &dir, uint64_t seed) {
    ax_plasma g{};
    ax_radiation light{10000, 1e11, 18, 0};
    check(ax_plasma_begin(&g, cell.count, seed));
    auto journal = create(dir / "photons.csv");
    journal << std::setprecision(17);
    journal << "seed,event,time_s,waiting_s,type,proton_id,electron_id,photon_eV,wavelength_nm,relative_eV,"
               "temperature_K,density_cm3,source_eV,flux_cm2_s,neutral\n";
    while (g.atoms < g.total) {
        ax_transition t{};
        check(ax_plasma_event(&g, &light, &t));
        journal << seed << ',' << g.emitted << ',' << g.time_s << ',' << t.wait_s << ",emit," << t.proton
                << ',' << t.electron << ',' << t.photon_eV << ',' << t.wavelength_nm << ',' << t.kinetic_eV
                << ',' << light.temperature << ',' << light.density_cm3 << ',' << light.energy_eV << ','
                << light.flux_cm2_s << ',' << g.atoms << '\n';
    }
    journal.close();
    std::cout << "origin/plasma  " << g.atoms << " H   " << g.time_s << " s   " << g.radiated_eV
              << " eV emitted   " << g.kinetic_draw_eV << " eV from bath\n";
    return ax_confine(&g, &cell);
}
static int run(Plan p, const fs::path &dir, bool xyz, bool verify, bool frames, uint64_t plasmaSeed) {
    fs::create_directories(dir);
    std::unique_ptr<ax_world, decltype(&ax_destroy)> world(
        p.label == "origin" ? fromPlasma(p.c, dir, plasmaSeed) : ax_create(&p.c), ax_destroy);
    if (!world)
        throw std::runtime_error(ax_error());
    auto data = create(dir / "series.csv");
    std::ofstream traj;
    data << "step,time_fs,target_K,tau_fs,temperature_K,count,kinetic_eV,potential_eV,bath_eV,work_eV,"
            "corrected_eV,pressure_MPa,mean_density_g_cm3,coordination,dense,ordered,mean_order,largest,"
            "second,domains\n";
    if (xyz)
        traj = create(dir / "trajectory.xyz");
    if (frames)
        fs::create_directories(dir / "frames");
    uint32_t frame = 0;
    bool ok = true;
    auto record = [&](const std::string &stage) {
        ax_stats s{};
        check(ax_observe(world.get(), &s));
        output(world.get(), data, xyz ? &traj : nullptr, s);
        if (frames) {
            std::vector<char> save(ax_save_size(world.get()));
            check(ax_save(world.get(), save.data(), save.size()));
            auto f = create(dir / "frames" / (std::to_string(frame++) + ".axm"));
            f.write(save.data(), save.size());
            f.close();
        }
        if (!stage.empty()) {
            snapshot(world.get(), dir / stage);
            std::cout << p.label << "/" << stage << "   " << s.time / 1000 << " ps    " << s.temperature
                      << " K   dense=" << s.dense << "   order=" << s.ordered << "   cluster=" << s.largest
                      << "/" << s.count << std::endl;
            if (verify && !criterion(p.label, stage, s)) {
                std::cerr << "checkpoint outside test range\n";
                ok = false;
            }
        }
    };
    record("start");
    for (auto &part : p.stages) {
        check(ax_bath(world.get(), part.target, part.tau));
        while (part.count) {
            auto steps = std::min(p.interval, part.count);
            check(ax_step(world.get(), steps));
            part.count -= steps;
            record(part.count ? "" : part.name);
        }
    }
    data.close();
    if (xyz)
        traj.close();
    return ok ? 0 : 1;
}
int main(int argc, char **argv) {
    try {
        if (argc < 3 || std::string(argv[1]) == "--help") {
            std::cout << "axiom-run origin|hydrogen|argon|water|ice|merge|silicon DIRECTORY [--verify] "
                         "[--xyz] [--frames] [--every N] [--seed N] [--gas-seed N]\n";
            return argc > 1 ? 0 : 2;
        }
        uint64_t gasSeed = 31;
        Plan p = plan(argv[1]);
        bool xyz = false, verify = false, frames = false;
        for (int i = 3; i < argc; i++) {
            std::string option = argv[i];
            if (option == "--xyz")
                xyz = true;
            else if (option == "--verify")
                verify = true;
            else if (option == "--frames")
                frames = true;
            else if ((option == "--every" || option == "--seed" || option == "--gas-seed") && i + 1 < argc) {
                std::string v = argv[++i];
                uint64_t n = 0;
                auto [end, ec] = std::from_chars(v.data(), v.data() + v.size(), n);
                if (ec != std::errc{} || end != v.data() + v.size())
                    throw std::runtime_error("Invalid integer");
                if (option == "--gas-seed")
                    gasSeed = n;
                else if (option == "--seed")
                    p.c.seed = n;
                else if (n > 0 && n <= 1000000)
                    p.interval = uint32_t(n);
                else
                    throw std::runtime_error("Invalid interval");
            } else
                throw std::runtime_error("Invalid option: " + option);
        }
        return run(p, argv[2], xyz, verify, frames, gasSeed);
    } catch (const std::exception &e) {
        std::cerr << "axiom-run: " << e.what() << "\n";
        return 2;
    }
}
