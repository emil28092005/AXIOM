#pragma once
#include "record.hpp"
#include "slab.hpp"
#include "drive_file.hpp"
#include <iostream>
#include <chrono>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>
namespace layers {
struct Lock {
    int fd = -1;
    explicit Lock(const fs::path &root) {
        fd = ::open(root.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        require(fd >= 0, "Cannot open output directory");
        if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
            ::close(fd);
            throw std::runtime_error("Experiment is busy");
        }
    }
    Lock(const Lock &) = delete;
    ~Lock() {
        if (fd >= 0)
            ::close(fd);
    }
};

inline void report(int stage, int step, const Chain &q) {
    auto x = q.centres();
    auto s = analyze(q.box.L, x);
    Lattice a(q.box.L, x);
    std::cout << names[stage] << " " << step << "/" << totals[stage] << "   " << q.T << " K   " << q.beads()
              << " slices   " << s.pattern << "   FCC " << a.fcc << "   HCP " << a.hcp << "   rho "
              << q.box.density << std::endl;
}
inline void provenance(const fs::path &root, const Batch &batch) {
    std::ostringstream s;
    s << "id,source,cell,seed,proton_a,proton_b,electron_a,electron_b\n";
    for (int i = 0; i < count; ++i)
        s << i + 1 << ',' << i / 32 + 1 << ',' << i / 4 + 1 << ',' << batch.seeds[i / 4] << ','
          << batch.proton[2 * i] << ',' << batch.proton[2 * i + 1] << ',' << batch.electron[2 * i] << ','
          << batch.electron[2 * i + 1] << '\n';
    atomic(root / "parents.csv", s.str());
}
inline void initialize(const fs::path &root, const Plan &p, const std::array<fs::path, 3> &origins,
                       bool publishPlan = true) {
    fs::create_directory(root / "frames");
    std::array<fs::path, 3> copied;
    for (int k = 0; k < 3; k++) {
        copied[k] = root / "input" / std::to_string(k + 1);
        auto dst = copied[k] / "origin";
        fs::create_directories(dst / "feed");
        for (int i = 0; i < 8; i++) {
            const auto part = fs::path("feed") / (std::to_string(i) + ".axm");
            fs::copy_file(origins[k] / "origin" / part, dst / part);
        }
        if (fs::exists(origins[k] / "origin" / "joined.axq"))
            fs::copy_file(origins[k] / "origin" / "joined.axq", dst / "joined.axq");
        fs::copy_file(origins[k] / "origin" / "feed" / "emission.csv", dst / "feed" / "emission.csv");
        for (const char *name : {"feed/lineage.csv", "feed/cells.csv", "feed/pairing.csv", "source.txt"}) {
            const auto part = origins[k] / "origin" / name;
            if (fs::is_regular_file(part))
                atomic(dst / name, readSmall(part, 65536));
        }
    }
    auto b = combine(copied);
    provenance(root, b);
    if (publishPlan)
        putPlan(root, p);
}
inline Chain recall(const fs::path &root, int stage) {
    int actual = 0;
    auto q = Checkpoint{}.restore(root / (std::string(names[stage]) + ".axp"), actual);
    require(stage == actual && int(q.sweeps) == totals[stage], "Incomplete stage");
    return q;
}
inline void publish(const fs::path &root, int stage, const Chain &q) {
    Checkpoint{}.save(root / (std::string(names[stage]) + ".axp"), stage, q);
    report(stage, int(q.sweeps), q);
}
template <class OnSlip, class OnFrame>
inline void quench(Chain &q, int moves, OnSlip onSlip, OnFrame onFrame) {
    q.prepare(9);
    for (int i = 1; i <= totals[Quench]; i++) {
        q.sweep();
        for (int j = 0; j < moves; j++) {
            auto v = glide(q);
            if (v.accepted)
                onSlip(i, j + 1, v);
        }
        if (i % 20 == 0)
            onFrame(q);
    }
}
inline void prepare(const fs::path &root, Plan p) {
    auto batch = combine({root / "input/1", root / "input/2", root / "input/3"});
    Press m(batch);
    double e = m.balance(), peak = 0, isolated = 0, ref = e;
    Vec mean = m.drift();
    int frame = 0, block = 0;
    Record feed;
    m.prepare(p.density, [&](const Press &s, const char *) {
        auto f = read(s, e);
        require(norm(s.drift() - mean) < 1.e-10, "Momentum mismatch");
        peak = std::max(peak, std::abs(f.drift));
        if (s.time <= 6000.)
            ref = s.balance();
        else
            isolated = std::max(isolated, std::abs(s.balance() - ref));
        if (frame % 2 == 0)
            feed.add(f);
        if (frame % 20 == 0) {
            feed.flush(root, Feed, block++);
            feed = Record{};
        }
        ++frame;
    });
    require(peak < .02 && isolated < .002, "Excessive integration drift");
    std::cout << "96 centres from 24 cells. Max |dE| " << peak << " eV, isolated " << isolated << " eV"
              << std::endl;
    Chain q(m.box, m.r, 1, p.temperature, p.seed);
    require(std::abs(m.U - q.energy() * count * kb) < 1.e-8, "Projection energy mismatch");
    Record search;
    search.add(read(q, Search));
    for (int i = 0; i < totals[Search]; i++) {
        q.amplitudeK = p.field * std::clamp((4000 - i) / 1000., 0., 1.);
        q.sweep();
        if (q.sweeps % 100 == 0)
            search.add(read(q, Search));
        if (q.sweeps % 1000 == 0) {
            search.flush(root, Search, int(q.sweeps / 1000) - 1);
            search = Record{};
            report(Search, int(q.sweeps), q);
        }
    }
    q.amplitudeK = 0;
    publish(root, Search, q);
    Record frozen;
    std::ostringstream slips;
    slips << std::setprecision(17)
          << "sweep,trial,slab_center,slab_width,moved,dx_A,dy_A,delta_K,sequence\n";
    quench(
        q, p.glide,
        [&](int i, int trial, const Slab &v) {
            slips << i << ',' << trial << ',' << v.z0 << ',' << v.width << ',' << v.affected << ','
                  << v.step.x << ',' << v.step.y << ',' << v.delta << ','
                  << analyze(q.box.L, q.centres()).pattern << '\n';
        },
        [&](const Chain &c) { frozen.add(read(c, Quench)); });
    if (p.glide)
        atomic(root / "glides.csv", slips.str());
    frozen.flush(root, Quench, 0);
    publish(root, Quench, q);
}
inline void equilibrate(const fs::path &root, int stage) {
    auto q = recall(root, stage == Hot ? Quantum : Quench);
    if (stage == Hot)
        q.prepare(60.);
    else {
        const Cell c(dimensions(.0315));
        auto cfg = getPlan(root);
        auto x = cfg.driven ? projection(root) : q.centres();
        for (auto &p : x)
            p = product(p, parts(c.L, q.box.L));
        q = Chain(c, x, 16, 21., cfg.quantumSeed);
    }
    Record log;
    log.add(read(q, stage));
    for (int step = 1; step <= totals[stage]; step++) {
        q.sweep();
        if (step % 10 == 0)
            log.add(read(q, stage));
        if (step % 100 == 0) {
            log.flush(root, stage, step / 100 - 1);
            log = Record{};
            report(stage, step, q);
        }
    }
    publish(root, stage, q);
}
inline void release(const fs::path &root, int stopAfter = 0) {
    int stage = Quantum;
    auto cache = root / "pressure.axp";
    Chain q = fs::exists(cache) ? Checkpoint{}.restore(cache, stage) : recall(root, Quantum);
    require(fs::exists(cache) ? stage >= P12 : stage == Quantum, "Bad pressure checkpoint");
    if (stage == Quantum)
        stage = P12;
    int blocks = 0;
    for (; stage <= P4; stage++) {
        const int P = 64 << (stage - P12);
        const double t = stage == P12 ? 12. : stage == P6 ? 6. : 4.2;
        if (q.beads() < P) {
            while (q.beads() < P)
                q.refine();
            q.prepare(t);
        }
        require(q.beads() == P && q.T == t && q.sweeps % 100 == 0 && q.trials == q.sweeps,
                "Invalid pressure checkpoint");
        while (q.sweeps < unsigned(totals[stage])) {
            int block = int(q.sweeps / 100);
            Record frames;
            std::ostringstream volumes;
            volumes << std::setprecision(17);
            for (int i = 0; i < 100; i++) {
                q.isobaric(.101325);
                volumes << q.sweeps << " " << volume(q.box.L) << " " << q.changes << " " << q.limited
                        << "\n";
                if (q.sweeps % 10 == 0)
                    frames.add(read(q, stage));
            }
            atomic(root / "frames" / (key(stage, block) + ".vol"), volumes.str());
            frames.flush(root, stage, block);
            Checkpoint{}.save(cache, stage, q);
            report(stage, int(q.sweeps), q);
            if (++blocks == stopAfter)
                return;
        }
        publish(root, stage, q);
    }
}
constexpr int blocks[Stages] = {14, 12, 1, 10, 9, 2, 4, 14};
inline void catalog(const fs::path &root, int last) {
    std::ostringstream s;
    s << header;
    for (int stage = 0; stage <= last; ++stage)
        for (int b = 0; b < blocks[stage]; ++b)
            s << readSmall(root / "frames" / (key(stage, b) + ".csv"));
    atomic(root / "history.csv", s.str());
}
struct Measurements {
    double V = 0, variance = 0, Vm = 0, density = 0, bulk = 0;
};
inline Measurements measure(const fs::path &root) {
    int n = 0, accepted = 0, limited = 0;
    double mean = 0, var = 0;
    for (int b = 0; b < blocks[P4]; b++) {
        std::istringstream s(readSmall(root / "frames" / (key(P4, b) + ".vol")));
        for (int i = 1; i <= 100; i++) {
            int t = 0, a = 0, l = 0;
            double v = 0;
            s >> t >> v >> a >> l;
            require(s && t == b * 100 + i && between(v, count / .036, count / .018) && a >= accepted &&
                        l >= limited && a - accepted + l - limited <= 1,
                    "Invalid volume trace");
            accepted = a;
            limited = l;
            if (t <= 400)
                continue;
            double d = v - mean;
            mean += d / ++n;
            var += d * (v - mean);
        }
        s >> std::ws;
        require(s.eof(), "Unexpected volume data");
    }
    var /= n;
    require(n == 1000 && var > 0. && accepted > 10 && limited == 0, "Insufficient pressure sampling");
    double molar = mean * .602214076 / count;
    return {mean, var, molar, 2. * properties(AX_HYDROGEN).mass * 1000. / molar,
            13.80649 * 4.2 * mean / var};
}
inline std::string medium(Measurements m) {
    std::ostringstream s;
    s << std::setprecision(17)
      << "pressure_target_MPa,beads,runs,molar_cm3,bulk_modulus_MPa,temperature_K,measured_sweeps\n"
      << "0.101325,256,1," << m.Vm << ',' << m.bulk << ",4.2,1000\n";
    return s.str();
}
inline std::string results(const fs::path &root) {
    auto m = measure(root);
    std::ostringstream text;
    text << std::setprecision(15)
         << "{\n  \"molecules\": 96, \"pressure_MPa\": 0.101325, \"slices\": 256, \"temperature_K\": 4.2,\n"
         << "  \"volume_A3\": " << m.V << ", \"variance_A6\": " << m.variance << ", \"molar_cm3\": " << m.Vm
         << ",\n  \"density_kg_m3\": " << m.density << ", \"bulk_MPa\": " << m.bulk
         << ", \"compression_m_s\": " << std::sqrt(1.e6 * m.bulk / m.density) << ",\n  \"states\": [\n";
    for (int stage : {Quench, Quantum, Hot, P4}) {
        auto q = recall(root, stage);
        auto r = q.centres();
        auto a = analyze(q.box.L, r);
        auto peak = scan(q.box.L, r).front();
        Lattice b(q.box.L, r);
        double hcp = 0, fcc = 0, meanPeak = 0;
        for (const auto &plane : q.positions) {
            Lattice t(q.box.L, plane);
            hcp += double(t.hcp) / q.beads();
            fcc += double(t.fcc) / q.beads();
            meanPeak += scatter(q.box.L, plane, peak.h) / q.beads();
        }
        text << "    {\"stage\": \"" << names[stage] << "\", \"sequence\": \"" << a.pattern
             << "\", \"fcc\": " << b.fcc << ", \"hcp\": " << b.hcp << ", \"slice_fcc\": " << fcc
             << ", \"slice_hcp\": " << hcp << ", \"max_wave\": [" << peak.h[0] << ", " << peak.h[1] << ", "
             << peak.h[2] << "], \"peak_centroids\": " << peak.intensity
             << ", \"peak_slices\": " << meanPeak << ", \"rms_path_A\": " << q.radius() << "}"
             << (stage == P4 ? "\n" : ",\n");
    }
    text << "  ]\n}\n";
    return text.str();
}
inline void finish(const fs::path &root) {
    catalog(root, P4);
    atomic(root / "medium.axv", medium(measure(root)));
    atomic(root / "summary.json", results(root));
}
inline void simulate(const fs::path &root, Plan p, int last) {
    if (p.driven) {
        (void)projection(root);
    }
    if (!fs::exists(root / "quench.axp"))
        prepare(root, p);
    if (last == Quench) {
        catalog(root, last);
        return;
    }
    for (int stage : {Quantum, Hot})
        if (!fs::exists(root / (std::string(names[stage]) + ".axp")))
            equilibrate(root, stage);
    if (last == Hot) {
        catalog(root, last);
        return;
    }
    if (!fs::exists(root / "4K.axp"))
        release(root);
    finish(root);
    std::cout << readSmall(root / "summary.json") << std::endl;
}
} // namespace layers
