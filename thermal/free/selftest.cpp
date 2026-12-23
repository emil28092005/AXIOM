#include "space.hpp"
#include <iostream>

using namespace vacuum;

static void close(double a, double b, double error, const char *why) {
    if (!std::isfinite(a + b) || std::abs(a - b) > error)
        throw std::runtime_error(std::string(why) + "  " + std::to_string(a) + " vs " + std::to_string(b));
}

// Direct radial integration, distinct spacing, no interpolation or Rattle table.
static double reference(double d, double s) {
    double sum = 0;
    constexpr double h = .0005;
    for (int i = 0; i < 24000; ++i) {
        double r = std::max(0., d - 6.) + (i + .5) * h;
        sum += Packet::raw(r) * r * (std::exp(-sq((r - d) / (2 * s))) - std::exp(-sq((r + d) / (2 * s))));
    }
    return sum * h / (2 * std::sqrt(pi) * s * d);
}

int main() {
    try {
        Space space;
        for (double r : {.2, .9, 1.4997, 1.5071, 2.573, 3.55, 3.777, 5.123, 12.875, 39.997, 40.31, 100.}) {
            Vec g{};
            double u = space.pair<true>({r, 0, 0}, &g);
            close(u, Packet::raw(r), 5.e-7 * std::max(1., std::abs(u)), "Open SG");
            double h = 1.e-6;
            close(g.x, (space.pair({r + h, 0, 0}) - space.pair({r - h, 0, 0})) / (2 * h),
                  3.e-6 * std::max(1., std::abs(g.x)), "Open derivative");
        }
        for (double sigma : {.25, .35, .40, .45, .48}) {
            Packet p(sigma);
            double g;
            require(p.pair(0, g) > 0 && std::isfinite(g), "Finite overlap");
            for (double r :
                 {.7, 1.8021, 2.763, 3.452, 3.996, 4.4217, 4.9, 10.03, 20.22, 39.999, 40.01, 80.}) {
                double d, u = p.pair(r * r, d);
                close(u, reference(r, sigma), 3.e-7 * std::max(1., std::abs(u)), "Packet value");
                double h = 1.e-6;
                close(r * d, (p.pair(sq(r + h), g) - p.pair(sq(r - h), g)) / (2 * h),
                      4.e-6 * std::max(1., std::abs(d * r)), "Packet derivative");
            }
        }
        Random rng{41047};
        State original;
        for (int i = 0; i < count; ++i) {
            original.r[i] = Vec{double(i % 4), double(i / 4 % 4), double(i / 16)} * 4.25 + rng.cube() * .12;
            original.v[i] = rng.thermal() * .0007;
        }
        Body a(original, std::make_shared<Packet>(.4));
        auto b = a;
        const Vec shift{4., -2., 1.}, boost{.0008, -.0002, .001};
        for (int i = 0; i < count; ++i) {
            b.r[i] += shift;
            b.v[i] += boost;
        }
        b.forces();
        const double e0 = a.total();
        for (int t = 0; t < 400; ++t) {
            a.step(.25);
            b.step(.25);
        }
        close(a.total(), e0, .01, "Verlet conservation");
        close(norm(mean(a.v) - mean(original.v)), 0., 1.e-14, "Momentum");
        close(norm(a.spin() - original.spin()), 0., 1.e-12, "Angular momentum");
        for (int i = 0; i < count; ++i)
            close(norm(b.r[i] - a.r[i] - shift - boost * a.time), 0., 1.e-11, "Galilean invariance");
        for (auto &v : a.v)
            v *= -1;
        for (int t = 0; t < 400; ++t)
            a.step(.25);
        for (int i = 0; i < count; ++i)
            close(norm(a.r[i] - original.r[i]), 0., 1.e-11, "Time reversal");
        a.damp(.75);
        close(a.balance(), e0, 1.e-8, "Heat accounting");
        require(a.heat < 0, "Dissipation");
        OpenChain q(Space{}, original.r, 16, 4.2, 42);
        for (int i = 0; i < 10; ++i)
            q.sweep();
        close(norm(mean(q.centres()) - mean(original.r)), 0., 1., "No spatial wrapping");
        OpenRing single(q.positions, 4.2, 77, .5, 1), multi(q.positions, 4.2, 77, .5, 3);
        for (int t = 0; t < 16; ++t) {
            single.step();
            multi.step();
        }
        auto reading = single.read();
        close(reading.total(), multi.read().total(), 0., "Deterministic worker order");
        const double work = single.impulse(1, {.01, .003, -.002});
        close(single.read().total() - reading.total(), work, 1.e-12, "Quantum impulse");
        std::cout << "Free SG, quadrature, forces, invariants, reversibility, heat and open RPMD OK\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
