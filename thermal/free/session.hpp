#pragma once
#include "axiom_vacuum.h"
#include "packet.hpp"
#include "record.hpp"
#include <set>
namespace vacuum {
inline axvc_vec output(Vec a) { return {a.x, a.y, a.z}; }
inline Vec input(axvc_vec a) { return {a.x, a.y, a.z}; }
inline axvc_info origin(const fs::path &root, const axvc_plan *p, State &start) {
    auto feed = combine({root / "input/1", root / "input/2", root / "input/3"}, true);
    axvc_info d{};
    d.plan = p ? *p : axvc_plan{.4, 20., 800., 10000, 2};
    std::copy(feed.proton.begin(), feed.proton.end(), d.proton);
    std::copy(feed.electron.begin(), feed.electron.end(), d.electron);
    std::copy(feed.seeds.begin(), feed.seeds.end(), d.chamber_seed);
    start = State{feed.r, feed.v};
    return d;
}
inline void validate(const axvc_info &d) {
    auto &p = d.plan;
    require(between(p.sigma_A, .25, .48) && between(p.first_tau_fs, 1., 1.e5) &&
                between(p.second_tau_fs, 1., 1.e5) && p.release_fs % AXVC_FRAME_FS == 0 &&
                p.release_fs <= AXVC_MAX_FS && std::has_single_bit(p.substeps) && p.substeps <= 8,
            "Invalid vacuum plan");
    require(d.elapsed_fs % AXVC_FRAME_FS == 0 && d.elapsed_fs <= AXVC_MAX_FS && d.hits <= AXVC_MAX_HITS,
            "Invalid recording length");
    std::set<u64> seen;
    for (auto k : d.chamber_seed)
        require(k > 0 && seen.insert(k).second, "Invalid source chambers");
    for (auto row : {d.proton, d.electron}) {
        seen.clear();
        for (unsigned j = 0; j < 192; ++j)
            require(row[j] && (row[j] - 1) / 8 == j / 8 && seen.insert(row[j]).second,
                    "Invalid charge lineage");
    }
}
inline void checkState(const State &s) {
    for (int i = 0; i < count; ++i)
        require(finite(s.r[i]) && extent(s.r[i]) < 3.e5 && finite(s.v[i]) && norm(s.v[i]) < .3,
                "Invalid or excessively energetic trajectory");
    require(between(s.heat, -1.e9, 1.e-6) && std::abs(s.work) < 1.e9, "Invalid energy ledger");
}
inline State restore(const axvc_frame &frame) {
    State s;
    s.time = frame.time_fs;
    s.work = frame.work_K;
    s.heat = frame.heat_K;
    for (int i = 0; i < count; ++i) {
        s.r[i] = input(frame.position[i]);
        s.v[i] = input(frame.velocity[i]);
    }
    checkState(s);
    return s;
}
inline void checkHit(const axvc_hit &h) {
    const auto dv = norm(input(h.delta_m_s));
    require(h.molecule >= 1 && h.molecule <= count && dv > 0. && dv <= 3000. + 1.e-9 &&
                h.time_fs <= AXVC_MAX_FS && h.time_fs % AXVC_FRAME_FS == 0,
            "Use a molecule from 1 to 96 and a nonzero impulse up to 3000 m/s");
}

struct Event {
    axvc_hit hit;
    Vec priorVelocity;
    double priorWork;
};
struct Session {
    axvc_info info;
    std::shared_ptr<const Packet> kernel;
    Body body;
    double initial;
    std::vector<axvc_frame> frames;
    std::vector<Event> events;

    static std::shared_ptr<const Packet> prepare(const axvc_info &d, const State &s) {
        validate(d);
        checkState(s);
        return std::make_shared<Packet>(d.plan.sigma_A);
    }
    explicit Session(axvc_info d, State s, std::shared_ptr<const Packet> existing = {})
        : info(d), kernel(existing ? existing : prepare(d, s)), body(s, kernel), initial(body.total()) {
        info.elapsed_fs = info.hits = 0;
        frames.push_back(reading());
    }
    axvc_frame reading() const {
        axvc_frame x{};
        const Structure g(body.r);
        x.time_fs = unsigned(body.time);
        x.hits = unsigned(events.size());
        x.largest = g.biggest();
        x.groups = g.clusters;
        x.edges = g.edges;
        x.outer = body.outer() + 1;
        x.kinetic_K = body.kinetic();
        x.localization_K = count * kernel->localization();
        x.potential_K = body.U;
        x.heat_K = body.heat;
        x.work_K = body.work;
        x.residual_K = body.balance() - initial;
        x.radius_A = body.radius();
        x.center = output(mean(body.r));
        x.drift = output(mean(body.v));
        x.angular = output(body.spin());
        for (int i = 0; i < count; ++i) {
            x.position[i] = output(body.r[i]);
            x.velocity[i] = output(body.v[i]);
        }
        return x;
    }
    void advance(int fs) {
        require(fs > 0 && fs % AXVC_FRAME_FS == 0 && fs <= int(AXVC_MAX_FS - info.elapsed_fs),
                "Use a positive multiple of 20 fs within the available duration");
        size_t end = frames.size() + fs / AXVC_FRAME_FS;
        if (frames.capacity() < end)
            frames.reserve(std::max(end, frames.size() + frames.size() / 2));
        auto &p = info.plan;
        while (frames.size() < end) {
            const bool early = body.time < 500;
            const int n = int(p.substeps) * (early ? 2 : 1);
            const double tau = body.time < p.release_fs ? (early ? p.first_tau_fs : p.second_tau_fs) : 0.;
            for (int j = 0; j < AXVC_FRAME_FS * n; ++j)
                body.step(1. / n, tau);
            checkState(body);
            frames.push_back(reading());
            info.elapsed_fs = frames.back().time_fs;
        }
    }
    void kick(int i, axvc_vec delta) {
        require(events.size() < AXVC_MAX_HITS, "Too many impulses");
        axvc_hit h{info.elapsed_fs, u32(i), delta, 0.};
        checkHit(h);
        Vec change = input(delta) * 1.e-5;
        require(norm(body.v[i - 1] + change) < .3, "Excessive total speed");
        events.push_back({h, body.v[i - 1], body.work});
        body.impulse(i - 1, change);
        events.back().hit.work_K = body.work - events.back().priorWork;
        info.hits = u32(events.size());
        frames.back() = reading();
    }
    void trim(int fs, bool remove) {
        require(fs >= 0 && fs <= int(info.elapsed_fs) && fs % AXVC_FRAME_FS == 0,
                "Choose a recorded multiple of 20 fs");
        frames.resize(1 + fs / AXVC_FRAME_FS);
        body = Body(restore(frames.back()), kernel);
        events.resize(frames.back().hits);
        while (remove && !events.empty() && events.back().hit.time_fs == unsigned(fs)) {
            const Event &e = events.back();
            body.v[e.hit.molecule - 1] = e.priorVelocity;
            body.work = e.priorWork;
            events.pop_back();
        }
        info.elapsed_fs = fs;
        info.hits = u32(events.size());
        frames.back() = reading();
    }
    State before() const {
        State first = restore(frames.front());
        for (int j = int(frames.front().hits) - 1; j >= 0; --j) {
            const auto &e = events[j];
            first.v[e.hit.molecule - 1] = e.priorVelocity;
        }
        first.work = 0;
        return first;
    }
    void replay() const {
        Session fresh(info, before(), kernel);
        size_t j = 0;
        for (auto &frame : frames) {
            if (frame.time_fs)
                fresh.advance(AXVC_FRAME_FS);
            while (j < events.size() && events[j].hit.time_fs == frame.time_fs) {
                auto &e = events[j++];
                fresh.kick(e.hit.molecule, e.hit.delta_m_s);
                require(!std::memcmp(&e, &fresh.events.back(), sizeof(e)), "Impulse replay diverged");
            }
            require(!std::memcmp(&frame, &fresh.frames.back(), sizeof(frame)), "Trajectory replay diverged");
        }
    }
    void write(const fs::path &path) const;
    static std::unique_ptr<Session> read(const fs::path &path);
};
} // namespace vacuum
