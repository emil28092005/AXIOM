#pragma once
#include "initial.hpp"
#include "pool.hpp"

namespace response {
constexpr double mass = 2. * 1.00782503223 * amu;
// Use the very same kinetic constant as in the imaginary-time action.
inline double frequency(int p, double t) {
    return p * t * std::sqrt(kb / (2. * mass * lambda));
}

struct Reading {
    Sites r{}, v{};
    double kinetic = 0, spring = 0, potential = 0;
    double total() const { return kinetic + spring + potential; }
    Vec meanVelocity() const {
        Vec sum{};
        for (auto v0 : v)
            sum += v0;
        return sum * (1. / count);
    }
};
struct Copy {
    Paths r, v, accel;
    std::vector<double> energy;
    explicit Copy(const Paths &x) : r(x), v(x.size()), accel(x.size()), energy(x.size()) {}

    template <class Boundary> void forces(int j, const Boundary &cell) noexcept {
        auto &a = accel[j];
        const auto &x = r[j];
        a.fill({});
        double u = count * cell.tail;
        for (int i = 1; i < count; i++) {
            for (int k = 0; k < i; k++) {
                Vec g{};
                double term = cell.template pair<true>(x[i] - x[k], &g);
                u += term;
                a[i] -= g;
                a[k] += g;
            }
        }
        for (auto &val : a)
            val *= kb / mass;
        energy[j] = u;
    }
    void half(double dt) {
        for (size_t j = 0; j < v.size(); j++)
            for (int i = 0; i < count; i++)
                v[j][i] += accel[j][i] * (.5 * dt);
    }
    Reading read(double omega2) const {
        Reading d;
        const double inv = 1. / r.size();
        for (size_t j = 0; j < r.size(); j++) {
            auto &next = r[j + 1 == r.size() ? 0 : j + 1];
            for (int i = 0; i < count; i++) {
                d.r[i] += r[j][i];
                d.v[i] += v[j][i];
                d.kinetic += length2(v[j][i]);
                d.spring += length2(r[j][i] - next[i]);
            }
            d.potential += energy[j];
        }
        d.kinetic *= .5 * mass * inv;
        d.spring *= .5 * mass * omega2 * inv;
        d.potential *= kb * inv;
        for (int i = 0; i < count; i++) {
            d.r[i] *= inv;
            d.v[i] *= inv;
        }
        return d;
    }
};

struct Experiment {
    Cell box;
    int p;
    double t;
    FreeRing propagator;
    std::array<Copy, 2> pair;
    Team workers;
    Experiment(const Source &s, u64 seed, double h, int threads)
        : box(s.L), p(int(s.r.size())), t(s.temperature), propagator(p, frequency(p, t), h),
          pair{Copy(s.r), Copy(s.r)}, workers(threads) {
        require(seed > 0 && between(t, 4., 60.), "Invalid source or velocity seed");
        require(p >= 16 && std::has_single_bit(unsigned(p)) && norm(s.L - dimensions(box.density)) < 1.e-7,
                "Invalid path geometry");
        for (auto &row : s.r)
            for (auto r : row)
                require(finite(r) && extent(r) <= 100., "Bad path position");
        Random rng{seed};
        Vec total{};
        for (auto &row : pair[0].v)
            for (auto &v : row) {
                v = rng.thermal() * std::sqrt(kb * p * t / mass);
                total += v;
            }
        total *= 1. / (count * p);
        for (auto &row : pair[0].v)
            for (auto &v : row)
                v -= total;
        pair[1].v = pair[0].v;
        forces();
    }
    void forces() {
        workers.run([this](int worker) noexcept {
            for (int j = worker; j < 2 * p; j += workers.size)
                pair[j % 2].forces(j / 2, box);
        });
        for (auto &a : pair)
            for (double u : a.energy)
                require(between(u, -1.e8, 1.e10), "Overlap or non-finite potential");
    }
    void step() {
        for (auto &a : pair) {
            a.half(propagator.h);
            propagator.advance(a.r, a.v);
        }
        forces();
        for (auto &a : pair)
            a.half(propagator.h);
    }
    double impulse(int id, Vec dv) {
        require(id >= 0 && id < count && norm(dv) <= .0200000001, "Invalid target or impulse");
        // Apply the same impulse to each bead. Relative velocities
        // inside the path do not change. The control is left untouched.
        auto &arm = pair[1];
        Vec v{};
        for (int j = 0; j < p; j++) {
            v += arm.v[j][id];
            arm.v[j][id] += dv;
        }
        return mass * (dot(v, dv) / p + .5 * length2(dv));
    }
    Reading read(int arm) const { return pair.at(arm).read(propagator.omega2); }
};
} // namespace response
