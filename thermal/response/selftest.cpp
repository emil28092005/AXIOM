#include "motion96.hpp"
#include <iostream>

using namespace response;
static void check(double got, double expected, double tolerance, const char *why) {
    if (!std::isfinite(got) || std::abs(got - expected) > tolerance)
        throw std::runtime_error(std::string(why) + "  " + std::to_string(got) + " vs " +
                                 std::to_string(expected));
}

static void modes(int p, double t, int index, double step) {
    double omega = frequency(p, t), freq = 2. * omega * std::sin(pi * index / p);
    FreeRing ring(p, omega, step);
    Paths r(p), v(p);
    for (int j = 0; j < p; j++) {
        double x = std::cos(2. * pi * j * index / p);
        r[j].fill({x, 0., .75});
        v[j].fill({0., x, -.007});
    }
    const int steps = 127;
    for (int k = 0; k < steps; k++)
        ring.advance(r, v);
    // Closed form of a Cayley step in a discrete Fourier mode. This also
    // tests the constant mode, exact drift, and the Nyquist endpoint.
    const double angle = 2 * steps * std::atan(.5 * step * freq);
    for (int j = 0; j < p; j++) {
        const double x = std::cos(2. * pi * j * index / p);
        for (int i : {0, 25, 95}) {
            check(r[j][i].x, x * std::cos(angle), 2.e-10, "position cosine");
            check(r[j][i].y, x * (index ? std::sin(angle) / freq : steps * step), 2.e-10, "position sine");
            check(v[j][i].x, -x * freq * std::sin(angle), 2.e-10, "velocity sine");
            check(v[j][i].y, x * std::cos(angle), 2.e-10, "velocity cosine");
            check(r[j][i].z, .75 - .007 * steps * step, 2.e-10, "centroid drift");
        }
    }
}

static double oscillator(int n) {
    FreeRing ring(16, frequency(16, 16.5), 1. / n);
    Paths r(16), v(16);
    for (auto &b : r)
        b.fill({1., 0., 0.});
    constexpr double k = .05;
    for (int j = 0; j < 20 * n; j++) {
        auto half = [&] {
            for (int i = 0; i < 16; i++)
                v[i][0].x -= r[i][0].x * .5 * k * k / n;
        };
        half();
        ring.advance(r, v);
        half();
    }
    return std::abs(r[0][0].x - std::cos(20 * k));
}

static void pair_dynamics(const Source &s) {
    Experiment e(s, 17, .5, 3);
    auto a = e.read(0);
    check(norm(a.meanVelocity()), 0., 1.e-15, "COM before");
    double work = e.impulse(67, {.0025, -.001, .01});
    auto b = e.read(1);
    check(b.total() - a.total(), work, 1.e-12, "external work");
    Paths original = e.pair[1].v;
    for (int i = 0; i < 24; i++)
        e.step();
    check(norm(e.read(0).meanVelocity()), 0., 1.e-14, "COM after");
    check(norm(e.read(1).meanVelocity() - b.meanVelocity()), 0., 1.e-14, "conserved impulse");
    for (auto &arm : e.pair)
        for (auto &plane : arm.v)
            for (auto &v : plane)
                v *= -1.;
    for (int i = 0; i < 24; i++)
        e.step();
    for (int j = 0; j < e.p; j++)
        for (int i = 0; i < count; i++) {
            check(norm(e.pair[1].r[j][i] - s.r[j][i]), 0., 2.e-10, "reversed geometry");
            check(norm(e.pair[1].v[j][i] + original[j][i]), 0., 2.e-10, "reversed velocity");
        }
}
int main(int argc, char **argv) {
    try {
        require(argc == 2, "Expected a sample path");
        for (int p : {16, 32, 64, 128, 256})
            for (int k : {0, 1, 3, p / 2})
                for (double dt : {.25, 1.})
                    modes(p, 30., k, dt);
        auto r1 = oscillator(1) / oscillator(2), r2 = oscillator(2) / oscillator(4);
        check(r1, 4., .005, "order of convergence, full step");
        check(r2, 4., .005, "order of convergence, half step");
        pair_dynamics(Source::read(argv[1]));
        std::cout << "40 free-mode runs, harmonic error ratios " << r1 << ", " << r2
                  << ", paired work, momentum, reverse all beads OK\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
