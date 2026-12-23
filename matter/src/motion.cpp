#include "motion.hpp"
namespace ax {
namespace {
constexpr int N = AX_MOLECULES;
constexpr double dof = 3. * (N - 1);
double massU() {
    return 2. * properties(AX_HYDROGEN).mass;
}
double mass() {
    return massU() * amu;
}
Vec wrapped(Vec p, double L) {
    auto f = [L](double v) { return v - L * std::nearbyint(v / L); };
    return {f(p.x), f(p.y), f(p.z)};
}
} // namespace

Motion::Motion(const std::array<const World *, AX_CELLS> &cells, const ax_plasma *gas, double gap) {
    require(cells.front() && between(gap, 0, 6), "Invalid gap between cells");
    double width = cells.front()->config.box;
    period(2 * (width + gap));
    for (int k = 0; k < AX_CELLS; ++k) {
        const auto *w = cells[k];
        require(w && w->config.box == width && w->config.boundary == AX_WALLS, "Supply equal walled cells");
        for (int j = 0; j < k; ++j)
            require(cells[j] != w, "A cell cannot supply two octants");
        auto ids = hydrogenSources(*w, gas ? gas + k : nullptr);
        Vec offset = Vec{(k & 1) - .5, ((k >> 1) & 1) - .5, ((k >> 2) & 1) - .5} * (width + gap);
        for (int j = 0; j < 8; ++j) {
            int index = 8 * k + j;
            u32 id = ids[j];
            auto it = std::find(w->id.begin(), w->id.end(), id);
            require(it != w->id.end(), "Unknown molecular parent");
            size_t i = it - w->id.begin();
            s.proton[index] = 8 * k + id;
            s.electron[index] = gas ? 8 * k + gas[k].occupant[id - 1] : 0;
            s.position[index / 2] += w->x[i] * .5;
            s.velocity[index / 2] += w->v[i] * .5;
            if (j % 2)
                s.position[index / 2] += offset;
        }
    }
    force();
}

Motion::Motion(const ax_sample &start, double temperature, u64 seed) {
    require(between(temperature, 0, 1200), "Classical temperature outside [0,1200] K");
    period(start.box);
    Random rng{seed};
    std::copy_n(start.proton, 2 * N, s.proton);
    std::copy_n(start.electron, 2 * N, s.electron);
    for (int i = 0; i < N; ++i) {
        s.position[i] = wrapped(start.centroid[i], s.box);
        s.velocity[i] = rng.thermal();
    }
    Vec drift = mean();
    double scale = std::sqrt(dof * kb * temperature / (mass() * relative(drift)));
    for (auto &v : s.velocity)
        v = (v - drift) * scale;
    force();
}

void Motion::period(double L) {
    // At most eight images per pair for a spherical cutoff of one box length.
    require(between(L, 9.79, 32.), "Molecular box outside 9.79..32 A");
    s.box = L;
    shift = potentialSG(L);
    tail = sgTail(L, shift, N / (L * L * L));
}
void Motion::force() {
    std::fill_n(s.force, N, Vec{});
    double potential = N * tail, closest = s.box * s.box;
    for (int i = 0; i < N; ++i) {
        for (int j = 0; j < i; ++j) {
            Vec d = wrapped(s.position[i] - s.position[j], s.box), gradient{};
            double r2 = length2(d);
            require(r2 > sq(1.5), "Molecular cores overlap. Reduce the step or compression.", AX_UNSTABLE);
            closest = std::min(closest, r2);
            potential += sgPair(d, s.box, shift, gradient);
            s.force[i] -= gradient * kb;
            s.force[j] += gradient * kb;
        }
    }
    s.closest = std::sqrt(closest);
    s.potential = potential * kb;
}
Vec Motion::mean() const {
    Vec sum{};
    for (auto v : s.velocity)
        sum += v;
    return sum * (1. / N);
}
double Motion::relative(Vec drift) const {
    double sum = 0;
    for (auto v : s.velocity)
        sum += length2(v - drift);
    return sum;
}
double Motion::kinetic() const {
    return .5 * mass() * relative({});
}
ax_motion_frame Motion::read() const {
    auto out = s;
    const Vec drift = mean();
    out.kinetic = kinetic();
    out.temperature = mass() * relative(drift) / (dof * kb);
    out.momentum = drift * (N * massU());
    out.q6 = centroidQ6(s.position, s.box);
    return out;
}
void Motion::relax(double dt, double temperature, double tau) {
    if (tau == 0)
        return;
    Vec drift = mean();
    double initial = relative(drift);
    double target = dof * kb * temperature / mass();
    if (initial < 1.e-25) {
        require(target == 0, "A rescaling bath cannot start a motionless sample", AX_UNSTABLE);
        return;
    }
    double weight = -std::expm1(-dt / tau);
    double scale = std::sqrt(1. + weight * (target / initial - 1.));
    const double before = kinetic();
    for (auto &v : s.velocity)
        v = drift + (v - drift) * scale;
    s.heat += kinetic() - before;
}
void Motion::advance(u32 count, double dt, double temperature, double tau) {
    double kick = .5 * dt / mass();
    for (u32 step = 0; step < count; ++step) {
        for (int i = 0; i < N; ++i) {
            s.velocity[i] += s.force[i] * kick;
            s.position[i] = wrapped(s.position[i] + s.velocity[i] * dt, s.box);
        }
        force();
        for (int i = 0; i < N; ++i)
            s.velocity[i] += s.force[i] * kick;
        relax(dt, temperature, tau);
        ++s.steps;
        s.time += dt;
    }
}
void Motion::run(u32 steps, double dt, double temperature, double tau) {
    require(steps > 0 && steps <= 100000 && between(dt, .01, .5) && between(temperature, 0, 1200) &&
                (tau == 0 || between(tau, dt, 1.e9)),
            "Invalid COM integration parameters");
    Motion trial = *this;
    trial.advance(steps, dt, temperature, tau);
    *this = trial;
}
void Motion::resize(double length) {
    Motion trial = *this;
    trial.period(length);
    for (auto &p : trial.s.position)
        p *= length / s.box;
    trial.force();
    trial.s.work += trial.s.potential - s.potential;
    *this = trial;
}
void Motion::kick(u32 id, Vec delta) {
    require(id >= 1 && id <= N && finite(delta) && norm(delta) <= .1 &&
                norm(s.velocity[id - 1] + delta) <= .15,
            "Invalid molecule index or excessive kick");
    double original = kinetic();
    s.velocity[id - 1] += delta;
    s.work += kinetic() - original;
}
Cryo Motion::project(u32 beads, double temperature, u64 seed) const {
    const double L = s.box;
    double density = N / (L * L * L);
    require(between(density, .018 - 1.e-14, .034 + 1.e-14),
            "Compress to 0.018..0.034 molecules per cubic A first");
    return Cryo({beads, 0, seed, std::clamp(density, .018, .034), temperature}, &s);
}
} // namespace ax
