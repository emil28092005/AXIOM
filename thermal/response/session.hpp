#pragma once
#include "axiom_response.h"
#include "motion96.hpp"
#include <memory>
#include <set>

namespace response {
inline axrp_vec external(Vec r) {
    return {r.x, r.y, r.z};
}
inline Vec internal(axrp_vec r) {
    return {r.x, r.y, r.z};
}
inline axrp_info ancestry(const fs::path &file) {
    axrp_info info{};
    auto path = file.parent_path() / "parents.csv";
    if (!fs::is_regular_file(fs::symlink_status(path)))
        return info;
    std::istringstream input(readSmall(path, 20000));
    std::string line;
    require(bool(std::getline(input, line)) &&
                line == "id,source,cell,seed,proton_a,proton_b,electron_a,electron_b",
            "Unknown parent table");
    info.traced = 1;
    for (int i = 0; i < count; i++) {
        require(bool(std::getline(input, line)) && std::count(line.begin(), line.end(), ',') == 7 &&
                    line.find_first_not_of("0123456789,") == std::string::npos,
                "Invalid parent row");
        std::replace(line.begin(), line.end(), ',', ' ');
        std::istringstream row(line);
        int molecule, source, cell;
        u64 seed;
        require(bool(row >> molecule >> source >> cell >> seed >> info.proton[i * 2] >>
                     info.proton[i * 2 + 1] >> info.electron[i * 2] >> info.electron[i * 2 + 1]) &&
                    molecule == i + 1 && source == i / 32 + 1 && cell == i / 4 + 1 && seed > 0 &&
                    (i % 4 == 0 || info.chamber_seed[i / 4] == seed),
                "Invalid parent index");
        info.chamber_seed[i / 4] = seed;
    }
    input >> std::ws;
    require(input.eof(), "Unexpected parent data");
    return info;
}
inline void validate(const axrp_info &info) {
    require(info.traced <= 1, "Invalid ancestry flag");
    std::set<u64> seen;
    for (auto k : info.chamber_seed)
        require(info.traced ? k > 0 && seen.insert(k).second : !k, "Invalid chamber identifiers");
    for (auto row : {info.proton, info.electron}) {
        seen.clear();
        for (unsigned j = 0; j < 192; j++)
            require(info.traced ? row[j] >= 1 && (row[j] - 1) / 8 == j / 8 && seen.insert(row[j]).second
                                : !row[j],
                    "Inconsistent charge labels");
    }
}
inline void parameters(u64 seed, int sub, int threads) {
    require(seed && seed < (1ULL << 53) && (sub == 1 || sub == 2 || sub == 4 || sub == 8) && threads >= 1 &&
                threads <= 16,
            "Expected seed 1..9007199254740991, substeps 1/2/4/8 and 1..16 threads");
}
inline double total(const axrp_arm &a) {
    return a.kinetic_eV + a.spring_eV + a.potential_eV;
}
inline void checkState(const Experiment &e) {
    for (auto &member : e.pair) {
        for (int j = 0; j < e.p; j++) {
            for (int i = 0; i < count; i++) {
                auto r = member.r[j][i], v = member.v[j][i];
                require(finite(r) && extent(r) <= 200. && finite(v) && extent(v) < 1.,
                        "Dynamics outside model");
            }
        }
    }
}
struct Session {
    Source source;
    axrp_info info;
    std::unique_ptr<Experiment> engine;
    std::vector<axrp_frame> record;
    std::vector<axrp_impulse> hits;
    double initial = 0., work = 0.;
    Session(Source input, axrp_info origin, u64 seed, int sub, int threads)
        : source(std::move(input)), info(origin) {
        validate(info);
        info.beads = u32(source.r.size());
        info.box = external(source.L);
        info.initial_temperature_K = source.temperature;
        info.input_crc32 = source.crc;
        reset(seed, sub, threads);
    }
    void reset(u64 seed, int sub, int threads) {
        parameters(seed, sub, threads);
        auto active = std::make_unique<Experiment>(source, seed, 1. / sub, threads);
        double h0 = active->read(0).total();
        require(between(h0, -100., 500.), "Initial energy outside model");
        engine = std::move(active);
        info.substeps = sub;
        info.seed = seed;
        info.elapsed_fs = info.impulses = 0;
        record.clear();
        hits.clear();
        work = 0.;
        initial = h0;
        record.push_back(current());
    }
    axrp_frame current() const {
        axrp_frame frame{};
        frame.time_fs = info.elapsed_fs;
        frame.impulses = info.impulses;
        frame.work_eV = work;
        for (int j : {0, 1}) {
            auto s = engine->read(j);
            auto &arm = frame.arm[j];
            arm.kinetic_eV = s.kinetic;
            arm.spring_eV = s.spring;
            arm.potential_eV = s.potential;
            arm.residual_eV = s.total() - initial - (j ? work : 0.);
            for (int i = 0; i < count; i++) {
                arm.position[i] = external(s.r[i]);
                arm.velocity[i] = external(s.v[i]);
            }
        }
        return frame;
    }
    void kick(int id, Vec dv) {
        require(id >= 1 && id <= count && norm(dv) <= 2000. + 1.e-9 && norm(dv) > 0 &&
                    hits.size() < AXRP_MAX_IMPULSES,
                "Invalid impulse or event limit");
        hits.push_back({info.elapsed_fs, u32(id), external(dv), 0.});
        double w = engine->impulse(id - 1, dv * .00001);
        hits.back().work_eV = w;
        work += w;
        ++info.impulses;
        record.back() = current();
    }
    void advance(int frames) {
        require(frames >= 1 && frames <= AXRP_MAX_FS - int(info.elapsed_fs), "Duration outside recording");
        for (int j = 0; j < frames; j++) {
            for (u32 step = 0; step < info.substeps; step++)
                engine->step();
            checkState(*engine);
            ++info.elapsed_fs;
            record.push_back(current());
        }
    }
    void write(const fs::path &) const;
    static std::unique_ptr<Session> read(const fs::path &, int threads);
};
} // namespace response
