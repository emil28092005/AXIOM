#include "workflow.hpp"
#include <memory>
namespace layers {
namespace {
constexpr int segment = 10;
constexpr int duration = 800;
static_assert(AX96_TICKS * segment == duration + 1600);

Batch thermal(const Chain &q, u64 seed) {
    require(q.beads() == 1 && q.T == 9., "Drive must start at the classical 9 K state");
    Random rng{seed};
    Batch b;
    b.r = q.centres();
    b.L = q.box.L;
    double m = 2 * properties(AX_HYDROGEN).mass * amu;
    double scale = std::sqrt(kb * 9. / m);
    Vec mean{};
    for (auto &u : b.v) {
        u = rng.thermal() * scale;
        mean += u * (1. / count);
    }
    double k = 0;
    for (auto &u : b.v) {
        u = u - mean;
        k += length2(u);
    }
    for (auto &u : b.v)
        u = u * (scale * std::sqrt(3. * (count - 1) / k));
    return b;
}
struct Trap {
    Vec goal;
    double k;
    double energy(Vec d) const { return .5 * plane * k * length2(goal - d); }
    Vec force(Vec d) const { return (goal - d) * k; }
};
struct Mechanism {
    ax96_origin source{};
    fs::path root;
    Track history;
    Press m;
    Sites reference{};
    double base = 0.;
    std::array<double, count> factor{};
    Vec step{};
    explicit Mechanism(fs::path dir, u64 seed)
        : root(std::move(dir)), m(thermal(recall(root, Quench), seed)) {
        history.h.source = identity(root);
        source.seed = history.h.seed = seed;
        auto initial = analyze(m.box.L, m.r);
        require(initial.pattern != "------", "Для сдвига нужны шесть различимых слоёв при 9 К");
        auto b = combine({root / "input/1", root / "input/2", root / "input/3"});
        source.box = recordOf(m.box.L);
        for (int i = 0; i < count; i++) {
            source.layer[i] = 1 + initial.assignment[i];
            for (int j : {2 * i, 2 * i + 1}) {
                source.proton[j] = b.proton[j];
                source.electron[j] = b.electron[j];
            }
        }
        base = m.balance();
        history.pages.push_back(observe(m, 0, {}, {}));
    }
    static double ramp(double u) {
        u = std::clamp(u, 0., 1.);
        return u * u * (3 - 2 * u);
    }
    Trap trap(double time) const {
        auto k = std::array{0., .05, .15, .4}[history.h.strength];
        return {step * ramp((time - 100.) / duration),
                k * ramp(time / 100.) * ramp((duration + 300 - time) / 200.)};
    }
    Vec displacement(const Sites &positions) const {
        Vec x{};
        for (int i = 0; i < count; i++)
            x += image(positions[i] - reference[i], m.box.L) * factor[i];
        x.z = 0;
        return x * (1. / plane);
    }
    void configure() {
        const auto &h = history.h;
        for (int i = 0; i < count; i++)
            factor[i] = int(source.layer[i]) == h.layer ? 1. : -double(plane) / (count - plane);
        double angle = h.angle * pi / 180., length = m.box.L.x / (4 * std::sqrt(3.));
        step = {length * std::cos(angle), length * std::sin(angle), 0};
        size_t start = (history.pages.size() - 1) / AX96_TICKS * AX96_TICKS;
        reference = endpoints(history.pages[start]);
    }
    void launch(int layer, int angle, int strength) {
        auto &h = history.h;
        require(!h.left, "A pulse is already running");
        require(history.pages.size() <= AX96_TICKS * AX96_MAX_PULSES, "Maximum number of pulses");
        require(validPulse(layer, angle, strength), "Invalid layer, direction or spring stiffness");
        h.layer = layer;
        h.angle = angle;
        h.strength = strength;
        h.left = AX96_TICKS;
        configure();
    }
    ax96_frame observe(const Press &p, int elapsed, Vec d, Trap driver) const {
        ax96_frame f{};
        const auto &h = history.h;
        f.time_fs = u32(p.time);
        f.elapsed_fs = elapsed;
        f.layer = h.layer;
        f.angle_deg = h.angle;
        f.strength = h.strength;
        f.temperature_K = p.temperature();
        f.kinetic_eV = p.kinetic();
        f.potential_eV = p.U;
        f.trap_eV = driver.energy(d);
        f.heat_eV = p.heat;
        f.work_eV = p.work;
        f.drift_eV = p.balance() + f.trap_eV - base;
        f.dx_A = d.x;
        f.dy_A = d.y;
        f.goal_x_A = driver.goal.x;
        f.goal_y_A = driver.goal.y;
        for (int i = 0; i < count; i++) {
            f.position[i] = recordOf(p.r[i]);
            f.velocity[i] = recordOf(p.v[i]);
        }
        auto motif = analyze(p.box.L, p.r).pattern;
        auto local = Lattice(p.box.L, p.r);
        f.hcp = local.hcp;
        f.fcc = local.fcc;
        std::memcpy(f.sequence, motif.data(), 6);
        require(std::abs(f.drift_eV) < .01 && norm(p.drift()) < 1.e-10,
                "Excessive energy or momentum residual");
        return f;
    }
    void advance(int refinement) {
        int steps = 20 << refinement;
        double dt = double(segment) / steps;
        if (!history.h.left)
            return;
        // The opposite force on the complement conserves total momentum.
        // Work is split between the two changes of the external restraint.
        // No trajectory is committed until all integration steps succeed.
        Press p = m;
        int offset = segment * (AX96_TICKS - history.h.left);
        auto d = displacement(p.r);
        auto kick = [&](Vec force) {
            for (int i = 0; i < count; i++)
                p.v[i] += force * (.5 * dt / p.mass * factor[i]);
        };
        for (int t = 0; t < steps; t++) {
            double time = offset + dt * t;
            auto tr = trap(time + .5 * dt);
            double dw = tr.energy(d) - trap(time).energy(d);
            kick(tr.force(d));
            p.step(dt);
            d = displacement(p.r);
            kick(tr.force(d));
            dw += trap(time + dt).energy(d) - tr.energy(d);
            p.work += dw;
            if (time + dt <= duration + 1200) {
                Vec v = p.drift();
                double start = p.kinetic(), relative = p.kinetic(v), target = 1.5 * kb * (count - 1) * 9.;
                require(relative > 1.e-20, "Immobile sample");
                double ratio = std::sqrt(1. - std::expm1(-dt / 80.) * (target / relative - 1.));
                for (auto &u : p.v)
                    u = v + (u - v) * ratio;
                p.heat += p.kinetic() - start;
            }
        }
        int elapsed = offset + segment;
        history.pages.push_back(observe(p, elapsed, d, trap(elapsed)));
        history.pages.back().refinement = u32(refinement);
        --history.h.left;
        m = p;
    }
    void restore(Track data) {
        require(history.h.source == data.h.source, "Parent mismatch");
        auto start = thermal(recall(root, Quench), data.h.seed);
        for (int i = 0; i < count; i++) {
            const auto &first = data.pages.front();
            require(norm(start.r[i] - vectorOf(first.position[i])) < 1.e-9 &&
                        norm(start.v[i] - vectorOf(first.velocity[i])) < 1.e-10,
                    "Invalid starting state");
        }
        auto &f = data.pages.back();
        auto b = start;
        b.r = endpoints(f);
        for (int i = 0; i < count; i++)
            b.v[i] = vectorOf(f.velocity[i]);
        Press p(b);
        p.work = f.work_eV;
        p.heat = f.heat_eV;
        p.time = f.time_fs;
        double e = Press(start).balance();
        require(std::abs(p.kinetic() - f.kinetic_eV) < 1.e-9 && std::abs(p.U - f.potential_eV) < 1.e-9 &&
                    std::abs(p.balance() + f.trap_eV - e - f.drift_eV) < 1.e-9 && norm(p.drift()) < 1.e-10,
                "Invalid drive energy or momentum");
        m = p;
        base = e;
        source.seed = data.h.seed;
        history = std::move(data);
        if (history.h.left)
            configure();
    }
    void undo() {
        auto t = history;
        size_t len = t.pages.size() - 1;
        if (t.h.left)
            len -= len % AX96_TICKS;
        else {
            require(len > 0, "Nothing to undo");
            len -= AX96_TICKS;
        }
        t.pages.resize(len + 1);
        auto &f = t.pages.back();
        t.h.left = 0;
        t.h.layer = int(f.layer);
        t.h.angle = int(f.angle_deg);
        t.h.strength = int(f.strength);
        restore(std::move(t));
    }
    void branch(const fs::path &out) const {
        require(!history.h.left && history.pages.size() > 1, "Finish at least one pulse first");
        require(identity(root) == history.h.source, "Source changed");
        require(fs::create_directories(out), "Use a new branch folder");
        Lock lock(out);
        auto p = getPlan(root);
        p.driven = true;
        initialize(out, p, {root / "input/1", root / "input/2", root / "input/3"}, false);
        for (auto name : {"quench.axp", "search.axp"})
            fs::copy_file(root / name, out / name);
        require(identity(out) == history.h.source, "Source inventory changed");
        if (p.glide)
            fs::copy_file(root / "glides.csv", out / "glides.csv");
        for (int stage = Feed; stage <= Quench; stage++)
            for (int k = 0; k < blocks[stage]; k++)
                for (auto ext : {".xyz", ".csv"}) {
                    auto file = fs::path("frames") / (key(stage, k) + ext);
                    fs::copy_file(root / file, out / file);
                }
        catalog(out, Quench);
        std::ostringstream s;
        s << std::setprecision(17)
          << "time_fs,pulse_fs,layer,angle_deg,stiffness,sequence,hcp,fcc,dx_A,dy_A,goal_x_A,goal_y_A,"
             "temperature_K,kinetic_eV,potential_eV,trap_eV,work_eV,heat_eV,drift_eV\n";
        for (auto &f : history.pages)
            s << f.time_fs << ',' << f.elapsed_fs << ',' << f.layer << ',' << f.angle_deg << ','
              << f.strength << ',' << f.sequence << ',' << f.hcp << ',' << f.fcc << ',' << f.dx_A << ','
              << f.dy_A << ',' << f.goal_x_A << ',' << f.goal_y_A << ',' << f.temperature_K << ','
              << f.kinetic_eV << ',' << f.potential_eV << ',' << f.trap_eV << ',' << f.work_eV << ','
              << f.heat_eV << ',' << f.drift_eV << '\n';
        atomic(out / "drive.csv", s.str());
        history.save(out / "drive.axd");
        (void)projection(out);
        putPlan(out, p);
    }
};
thread_local std::string last;
template <class F> int protect(F f) {
    last.clear();
    try {
        f();
        return 0;
    } catch (const std::exception &e) {
        last = e.what();
        return -1;
    } catch (...) {
        last = "Unknown AXIOM failure";
        return -1;
    }
}
} // namespace
} // namespace layers

using namespace layers;
struct ax96_world : Mechanism {
    using Mechanism::Mechanism;
};
extern "C" {
ax96_world *ax96_open(const char *root, uint64_t seed) {
    ax96_world *result = nullptr;
    protect([&] {
        require(root && *root, "Missing experiment path");
        auto p = fs::absolute(root);
        auto m = std::make_unique<ax96_world>(p, seed ? seed : 42);
        if (!seed && getPlan(p).driven)
            m->restore(Track::load(p / "drive.axd", m->history.h.source));
        result = m.release();
    });
    return result;
}
void ax96_close(ax96_world *world) {
    delete world;
}
const char *ax96_error() {
    return last.c_str();
}
int ax96_info(const ax96_world *w, ax96_origin *out) {
    return protect([&] {
        require(w && out, "Null argument");
        *out = w->source;
    });
}
int ax96_settings(const ax96_world *w, int *layer, int *angle, int *strength) {
    return protect([&] {
        require(w && layer && angle && strength, "Null argument");
        const auto &h = w->history.h;
        *layer = h.layer;
        *angle = h.angle;
        *strength = h.strength;
    });
}
int ax96_remaining(const ax96_world *w) {
    return w ? w->history.h.left : -1;
}
int ax96_length(const ax96_world *w) {
    return w ? int(w->history.pages.size()) : -1;
}
int ax96_push(ax96_world *w, int layer, int angle, int k) {
    return protect([&] {
        require(w, "Null world");
        w->launch(layer, angle, k);
    });
}
int ax96_refined_steps(ax96_world *w, int ticks, int refinement) {
    return protect([&] {
        require(w && ticks >= 0 && refinement >= 0 && refinement <= 2,
                "Invalid number of steps or refinement");
        while (ticks-- && w->history.h.left)
            w->advance(refinement);
    });
}
int ax96_steps(ax96_world *w, int ticks) {
    return ax96_refined_steps(w, ticks, 0);
}
int ax96_read(const ax96_world *w, int frame, ax96_frame *out) {
    return protect([&] {
        require(w && out && frame >= -1 && frame < ax96_length(w), "Invalid frame");
        *out = frame == -1 ? w->history.pages.back() : w->history.pages[frame];
    });
}
int ax96_undo(ax96_world *w) {
    return protect([&] {
        require(w, "Null world");
        w->undo();
    });
}
int ax96_save(const ax96_world *w, const char *path) {
    return protect([&] {
        require(w && path && *path, "Invalid path");
        require(!fs::exists(path), "Choose a new file");
        w->history.save(path);
    });
}
int ax96_load(ax96_world *w, const char *path) {
    return protect([&] {
        require(w && path && *path, "Invalid path");
        w->restore(Track::load(path, w->history.h.source));
    });
}
int ax96_branch(const ax96_world *w, const char *path) {
    return protect([&] {
        require(w && path && *path, "Invalid path");
        w->branch(fs::absolute(path));
    });
}
} // extern C
