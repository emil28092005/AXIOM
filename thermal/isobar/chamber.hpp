#pragma once
#include "record.hpp"

namespace isobar {
using namespace layers;
constexpr double conversion = 13.80649;                    // 1 k_B K / A^3 in MPa
constexpr double massDensity = 2015.65006446 / .602214076; // H2, kg/m^3 per A^-3
constexpr u32 maxSteps = 50000;
constexpr size_t headerBytes = 136, rowBytes = 92 + count * 3 * sizeof(float);
constexpr size_t maxBytes =
    headerBytes + sizeof(Sites) * Chain::limit + rowBytes * (2 * maxSteps / 10 + 1) + 4;
static_assert(rowBytes == 1244 && maxBytes < 14000000);

struct Conditions {
    u32 P;
    double temperature, pressure;
    u64 seed;
    u32 warm, production, from = 0, sourceCRC = 0;
    void validate() const {
        require(P >= 16 && P <= Chain::limit && std::has_single_bit(P),
                "Expected 16, 32, 64, 128 or 256 slices");
        require(between(temperature, 4., 20.) && between(pressure, 0., 5.),
                "Expected 4..20 K, pressure 0..5 MPa");
        require(seed > 0 && seed < (1ULL << 53), "Expected seed 1..9007199254740991");
        require(warm <= maxSteps && production >= 10 && production <= maxSteps && warm % 10 == 0 &&
                    production % 10 == 0,
                "Sweep counts in multiples of 10, maximum 50000");
        require(from == Hot || from == P4, "Expected cold or hot starting configuration");
    }
};

inline void geometry(Vec L) {
    const auto n = count / volume(L);
    require(finite(L) && between(n, .018 - 1.e-12, .036 + 1.e-12) && norm(L - dimensions(n)) < 1.e-8,
            "Invalid volume or cell shape");
}

// An independent diagnostic of the pressure. Differentiate the
// configurational log weight along a virtual cell dilation. The +1
// from choosing log(V) as proposal coordinate is removed here.
inline double mechanical(Chain &q, double h = 2.e-6) {
    const double up = q.logVolume(q.box.density * std::exp(-h), 0.);
    const double down = q.logVolume(q.box.density * std::exp(h), 0.);
    const double derivative = (up - down) / (2 * h) - 1.;
    const double p = derivative * conversion * q.T / volume(q.box.L);
    require(between(p, -1.e6, 1.e6), "Non-finite mechanical pressure");
    return p;
}

struct Reading {
    u32 index{}, accepted{}, limited{}, fcc{}, hcp{};
    Vec L{};
    double potential{}, kinetic{}, gyration{}, peak{}, slices{}, pressure{};
    using Centres = std::array<std::array<float, 3>, count>;
    Centres sites{};
    void validate(u32 sweep) const {
        require(index == sweep && accepted <= index && limited <= index - accepted && fcc <= count &&
                    hcp <= count - fcc,
                "Bad pressure frame");
        geometry(L);
        require(between(potential, -1.e5, 1.e8) && between(kinetic, -1.e8, 1.e8) &&
                    between(gyration, 0., 1.e4) && between(peak, 0., 1.00000001) &&
                    between(slices, 0., 1.00000001) && between(pressure, -1.e6, 1.e6),
                "Non-finite pressure frame");
        for (auto r : sites)
            for (float x : r)
                require(std::isfinite(x) && std::abs(x) < 100., "Invalid centroid");
    }
    static Reading measure(Chain &q) {
        Reading d;
        d.index = u32(q.sweeps);
        d.accepted = u32(q.changes);
        d.limited = u32(q.limited);
        d.L = q.box.L;
        auto r = q.centres();
        const Lattice order(d.L, r);
        d.fcc = order.fcc;
        d.hcp = order.hcp;
        d.potential = q.energy();
        d.kinetic = q.kinetic();
        d.gyration = sq(q.radius());
        d.peak = scatter(d.L, r, {0, 0, 6});
        for (auto &row : q.positions)
            d.slices += scatter(d.L, row, {0, 0, 6}) / q.beads();
        d.pressure = mechanical(q);
        for (int i = 0; i < count; i++)
            d.sites[i] = {float(r[i].x), float(r[i].y), float(r[i].z)};
        d.validate(d.index);
        return d;
    }
    void write(Checkpoint &s) const {
        s.put(index);
        s.put(accepted);
        s.put(limited);
        s.put(fcc);
        s.put(hcp);
        s.put(L);
        for (double x : {potential, kinetic, gyration, peak, slices, pressure})
            s.put(x);
        s.put(sites);
    }
    static Reading read(Checkpoint &s, u32 index) {
        Reading d;
        for (u32 *x : {&d.index, &d.accepted, &d.limited, &d.fcc, &d.hcp})
            *x = s.get<u32>();
        d.L = s.get<Vec>();
        for (double *x : {&d.potential, &d.kinetic, &d.gyration, &d.peak, &d.slices, &d.pressure})
            *x = s.get<double>();
        d.sites = s.get<Centres>();
        d.validate(index);
        return d;
    }
};

inline std::string parents(const fs::path &input) {
    auto path = input.parent_path() / "parents.csv";
    if (!fs::is_regular_file(fs::symlink_status(path)))
        return {};
    auto contents = readSmall(path, 20000);
    std::istringstream src(contents);
    std::string line;
    require(std::getline(src, line) &&
                line == "id,source,cell,seed,proton_a,proton_b,electron_a,electron_b",
            "Unknown parent table");
    std::array<u64, 24> seeds{};
    std::array<std::bitset<2 * count>, 2> labels{};
    for (int i = 0; i < count; ++i) {
        require(std::getline(src, line) && std::count(line.begin(), line.end(), ',') == 7 &&
                    line.find_first_not_of("0123456789,") == std::string::npos,
                "Invalid parent row");
        std::replace(line.begin(), line.end(), ',', ' ');
        std::istringstream row(line);
        int id, source, cell;
        u64 seed;
        require((row >> id >> source >> cell >> seed) && id - 1LL == i && source == i / 32 + 1 &&
                    cell == i / 4 + 1 && seed > 0,
                "Invalid parent index");
        if (i % 4 == 0) {
            require(std::find(seeds.begin(), seeds.end(), seed) == seeds.end(), "Duplicate chamber");
            seeds[i / 4] = seed;
        }
        require(seeds[i / 4] == seed, "Invalid chamber seed");
        for (auto &set : labels)
            for (int j = 0; j < 2; j++) {
                unsigned label;
                require((row >> label) && label >= 1 && label <= 2 * count &&
                            (label - 1) / 8 == unsigned(i / 4) && !set.test(label - 1),
                        "Invalid parent particle");
                set.set(label - 1);
            }
    }
    src >> std::ws;
    require(src.eof(), "Trailing parent data");
    return contents;
}
struct Run {
    Conditions conditions;
    Chain chain;
    std::vector<Reading> rows;
    [[nodiscard]] bool finished() const { return chain.sweeps == conditions.warm + conditions.production; }
    static Run start(const fs::path &input, Conditions a) {
        Checkpoint s;
        int stage;
        auto initial = s.restore(input, stage);
        a.from = u32(stage);
        a.sourceCRC = s.checksum(s.data.size() - 4);
        a.validate();
        require(initial.sweeps == u64(totals[stage]), "Input path is unfinished");
        geometry(initial.box.L);
        // Keep the native volume. Reinitialize every path at the input
        // centroid so that neither start needs a fitted density.
        Run run{a, Chain(initial.box, initial.centres(), int(a.P), a.temperature, a.seed), {}};
        run.rows.push_back(Reading::measure(run.chain));
        return run;
    }
    void save(const fs::path &out) const {
        auto &q = chain;
        auto &a = conditions;
        Checkpoint s;
        s.data = "AXNP0001";
        s.put(u32(count));
        s.put(a.P);
        s.put(a.temperature);
        s.put(a.pressure);
        s.put(a.seed);
        for (auto x : {a.warm, a.production, a.from, a.sourceCRC, u32(q.sweeps), u32(rows.size())})
            s.put(x);
        s.put(q.box.L);
        for (auto n : {q.rng.state, q.accepted, q.bridges, q.replaced, q.changes, q.limited})
            s.put(n);
        require(s.data.size() == headerBytes && rows.size() == q.sweeps / 10 + 1,
                "Bad pressure checkpoint");
        s.data.reserve(headerBytes + sizeof(Sites) * a.P + rowBytes * rows.size() + 4);
        for (const auto &row : q.positions)
            s.put(row);
        for (const auto &d : rows)
            d.write(s);
        s.put(s.checksum(s.data.size()));
        atomic(out / "isobar.axn", s.data);
    }
    void csv(const fs::path &out) const {
        auto &a = conditions;
        std::ostringstream data;
        data << std::setprecision(17)
             << "sweep,measured,T_K,p_MPa,volume_A3,n_A3,rho_kg_m3,p_mech_MPa,U_K,K_virial_K,gyration_A2,"
                "I006_centroids,I006_slices,fcc,hcp,accepted,limited\n";
        for (auto &d : rows) {
            const auto v = volume(d.L), n = count / v;
            data << d.index << ',' << int(d.index > a.warm) << ',' << a.temperature << ',' << a.pressure
                 << ',' << v << ',' << n << ',' << n * massDensity << ',' << d.pressure << ','
                 << d.potential << ',' << d.kinetic << ',' << d.gyration << ',' << d.peak << ',' << d.slices
                 << ',' << d.fcc << ',' << d.hcp << ',' << d.accepted << ',' << d.limited << '\n';
        }
        atomic(out / "isobar.csv", data.str());
    }
    static Run decode(Checkpoint &s) {
        s.cursor = 8;
        require(s.data.size() > headerBytes + 4 && s.data.starts_with("AXNP0001"), "Invalid AXN file");
        const auto crc = s.checksum(s.data.size() - 4);
        u32 check;
        std::memcpy(&check, s.data.data() + s.data.size() - 4, 4);
        require(check == crc, "Corrupt AXN file");
        require(s.get<u32>() == count, "Wrong number of molecules");
        Conditions a{};
        a.P = s.get<u32>();
        a.temperature = s.get<double>();
        a.pressure = s.get<double>();
        a.seed = s.get<u64>();
        for (auto x : {&a.warm, &a.production, &a.from, &a.sourceCRC})
            *x = s.get<u32>();
        a.validate();
        auto done = s.get<u32>(), frames = s.get<u32>();
        require(done % 10 == 0 && done <= a.warm + a.production && frames == done / 10 + 1 &&
                    s.data.size() == headerBytes + sizeof(Sites) * a.P + rowBytes * frames + 4,
                "Wrong pressure path counts");
        Vec L = s.get<Vec>();
        geometry(L);
        auto state = s.get<u64>();
        std::array<u64, 5> times{};
        for (auto &v : times)
            v = s.get<u64>();
        require(times[0] <= done * count && times[1] <= u64(done) * count * a.P && times[2] <= times[1] &&
                    times[3] <= done && times[4] <= done - times[3],
                "Invalid pressure counters");
        std::vector<Sites> paths(a.P);
        for (auto &row : paths) {
            row = s.get<Sites>();
            for (auto x : row)
                require(finite(x) && extent(x) <= 100., "Invalid pressure path");
        }
        Run run{a, Chain(Cell(L), paths.front(), int(a.P), a.temperature, state), {}};
        auto &q = run.chain;
        q.positions.swap(paths);
        q.reset();
        q.sweeps = q.trials = done;
        q.moves = done * count;
        q.accepted = times[0];
        q.bridges = times[1];
        q.replaced = times[2];
        q.changes = times[3];
        q.limited = times[4];
        run.rows.reserve(frames);
        for (u32 i = 0; i < frames; i++) {
            auto d = Reading::read(s, i * 10);
            if (i) {
                auto &last = run.rows.back();
                require(d.accepted >= last.accepted && d.limited >= last.limited &&
                            d.accepted - last.accepted + d.limited - last.limited <= 10,
                        "Non-monotone volume counters");
            }
            run.rows.push_back(d);
        }
        auto &last = run.rows.back();
        auto r = q.centres();
        require(last.accepted == q.changes && last.limited == q.limited && norm(last.L - L) < 1.e-10 &&
                    s.get<u32>() == crc,
                "Frame and header disagree");
        for (int i = 0; i < count; i++) {
            auto p = last.sites[i];
            require(norm(r[i] - Vec{p[0], p[1], p[2]}) < 1.e-5, "Centroid and path disagree");
        }
        return run;
    }
};
} // namespace isobar
