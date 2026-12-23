#pragma once
#include "packet.hpp"
#include "../response/motion96.hpp"

namespace vacuum {
struct Space {
    static constexpr double table[] = {
#include "sg.inc"
    };
    static_assert(std::size(table) == 15401);
    static constexpr double tail = 0;
    Vec fold(Vec p) const { return p; }

    // Unmodified Rattle SG with cubic Hermite interpolation in the table
    // and analytic continuation on each side. All 4560 pairs contribute.
    template <bool force = false> double pair(Vec d, Vec *gradient = nullptr) const noexcept {
        const double r = std::sqrt(length2(d));
        if (r < 1.5 || r >= 40) {
            if constexpr (force) {
                constexpr double a = .529177210544;
                const double x = r / a;
                double du = std::exp(1.713 - 1.5671 * x - .00993 * x * x) * (-1.5671 - .01986 * x);
                if (x >= .25) {
                    const double y = 1. / x, z = y * y, k = z * z * z;
                    const double t = 12.14 * k, u = 215.2 * k * z;
                    const double v = -143.1 * k * z * y, w = 4813.9 * k * z * z;
                    const double h = std::max(0., 8.248 * y - 1.);
                    du += std::exp(-h * h) * y *
                          (6 * t + 8 * u + 9 * v + 10 * w - 16.496 * h * y * (t + u + v + w));
                }
                *gradient = r > 0 ? d * (315775.0248 * du / (a * r)) : Vec{};
            }
            return Packet::raw(r);
        }
        const double x = (r - 1.5) * 400.;
        const int i = std::min(int(x), 15399);
        const double y = x - i, a = table[i], b = table[i + 1];
        const double m = i ? .5 * (b - table[i - 1]) : .5 * (b - Packet::raw(1.4975));
        const double n = i < 15399 ? .5 * (table[i + 2] - a) : .5 * (Packet::raw(40.0025) - a);
        const double k = 3 * (b - a) - 2 * m - n, q = 2 * (a - b) + m + n;
        if constexpr (force)
            *gradient = d * (400 * (m + y * (2 * k + 3 * y * q)) / r);
        return a + y * (m + y * (k + y * q));
    }
};

using OpenChain = Polymer<Space>;

struct OpenRing {
    Space space;
    response::Copy system;
    response::FreeRing propagator;
    response::Team threads;
    int beads;
    OpenRing(const response::Paths &r, double temperature, u64 seed, double h, int workers)
        : system(r), propagator(int(r.size()), response::frequency(int(r.size()), temperature), h),
          threads(workers), beads(int(r.size())) {
        Random rng{seed};
        Vec vc{};
        for (auto &row : system.v)
            for (auto &v : row) {
                v = rng.thermal() * std::sqrt(temperature * beads / kineticScale);
                vc += v;
            }
        vc *= 1. / (count * beads);
        for (auto &row : system.v)
            for (auto &v : row)
                v -= vc;
        forces();
    }
    void forces() {
        threads.run([this](int slot) noexcept {
            for (int j = slot; j < beads; j += threads.size)
                system.forces(j, space);
        });
        for (double u : system.energy)
            require(between(u, -1.e7, 1.e7), "Nonfinite or unstable path");
    }
    void step() {
        system.half(propagator.h);
        propagator.advance(system.r, system.v);
        forces();
        system.half(propagator.h);
    }
    double impulse(int id, Vec dv) {
        require(id >= 0 && id < count && norm(dv) <= .0300000001, "Invalid impulse");
        const auto a = read();
        for (auto &row : system.v)
            row[id] += dv;
        return mass * (dot(a.v[id], dv) + .5 * length2(dv));
    }
    response::Reading read() const { return system.read(propagator.omega2); }
    double spread(const Sites &r) const {
        double g = 0;
        for (const auto &row : system.r)
            for (int i = 0; i < count; ++i)
                g += length2(row[i] - r[i]);
        return std::sqrt(g / (count * beads));
    }
};
} // namespace vacuum
