#include "sim.hpp"
#include <iostream>
#include <iomanip>
#include <limits>
#include <numeric>
using namespace ax;
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
double &axis(Vec &v, int a) {
    return a == 0 ? v.x : a == 1 ? v.y : v.z;
}
void gradient(u32 kind) {
    // Off-equilibrium sample near periodic seams. Check all 3N partials
    // and the independent logarithmic volume derivative including phi_3.
    auto c = defaults(kind, AX_CLOUD, 30);
    c.boundary = AX_PERIODIC;
    c.box = properties(kind).sigma * (kind ? 4.6 : 6.3);
    World w(c);
    auto p = w.x;
    const auto forces = w.f;
    const double virial = w.virial;
    double worst = 0, net = 0;
    Vec sum{};
    for (u32 i = 0; i < w.count(); i++) {
        sum += forces[i];
        for (int a = 0; a < 3; ++a) {
            double h = 2.e-6;
            w.x = p;
            axis(w.x[i], a) += h;
            w.resetForces();
            double e = w.potential;
            w.x = p;
            axis(w.x[i], a) -= h;
            w.resetForces();
            double d = (w.potential - e) / (2 * h);
            Vec force = forces[i];
            worst = std::max(worst, std::abs(d - axis(force, a)));
        }
    }
    net = norm(sum);
    auto dilation = [&](double z) {
        w.x = p;
        for (auto &u : w.x)
            u *= z;
        w.config.box = c.box * z;
        w.resetForces();
        return w.potential;
    };
    double h = 1.e-6;
    double a = dilation(1 - h), b = dilation(1 + h);
    auto error = std::abs((a - b) / (2 * h) - virial) / (std::abs(virial) + 1.);
    std::cout << "field " << kind << " force_error=" << worst << " virial_error=" << error << " net=" << net
              << "\n";
    check(worst < 2.e-7 && error < 2.e-7 && net < 1.e-11, "Force or virial derivative mismatch");
}
void nve(u32 kind) {
    auto c = defaults(kind, AX_BULK, kind ? 216 : 256);
    c.tau = 0;
    World w(c);
    w.analyze();
    check(w.stats.ordered == w.count(), "Incorrect solid classification");
    check(std::abs(w.stats.coordination - (kind ? 4 : 12)) < 1.e-9, "Wrong crystal coordination");
    check(std::abs(w.stats.order - (kind ? .7453559924999299 : .5745242597140697)) < 1.e-9,
          "Spherical harmonic normalization");
    double baseline = w.potential + w.kinetic();
    double drift = 0;
    for (int i = 0; i < 30; i++) {
        w.advance(100);
        drift = std::max(drift, std::abs(w.potential + w.kinetic() - baseline) / std::abs(baseline));
    }
    w.analyze();
    std::cout << std::setprecision(7) << "NVE " << kind << " rel_max=" << drift
              << " p=" << norm(w.stats.momentum) << " ordered=" << w.stats.ordered << "/" << w.count()
              << " T=" << w.stats.temperature << "K\n";
    check(drift < .0004 && norm(w.stats.momentum) < 1.e-9, "NVE drift");
    check(w.stats.ordered > w.count() * .9, "Cold crystal unstable");
    // The evolving neighbor-list cache must be equivalent to a full rebuild.
    auto f = w.f;
    auto e = w.potential;
    w.resetForces();
    check(w.potential == e, "Pair list changed energy");
    for (u32 i = 0; i < w.count(); i++)
        check(length2(w.f[i] - f[i]) == 0, "Pair list changed forces");
}
void checkpoint(u32 kind) {
    auto c = defaults(kind, AX_CLOUD, 83);
    World w(c);
    w.advance(31);
    auto saved = w.save();
    auto other = World::load(saved);
    check(saved == other.save(), "Initial binary roundtrip");
    for (int j = 0; j < 20; j++) {
        w.advance(17);
        other.advance(8);
        other.advance(9);
        check(w.save() == other.save(), "Continuation differs from checkpoint");
    }
    auto before = w.save();
    for (auto ir : {0, 2, 8, 121, int(before.size()) - 1}) {
        auto bad = before;
        bad[ir] ^= 4;
        bool rejected = false;
        try {
            auto x = World::load(bad);
        } catch (Fault &e) {
            rejected = e.code == AX_BAD_SAVE;
        }
        check(rejected, "Corrupt state accepted");
    }
    bool refused = false;
    try {
        w.box(2 * w.mat().sigma, AX_WALLS, true);
    } catch (Fault &) {
        refused = true;
    }
    check(refused && w.save() == before, "Compression must roll back");
    w.apply({AX_HEAT, {}, {}, c.box, 4});
    w.apply({AX_COOL, {}, {}, c.box, 3});
    check(std::abs(w.kinetic() + w.potential - other.kinetic() - other.potential - w.work) < 1.e-9,
          "Editing work ledger");
    check(norm(w.mean() - other.mean()) < 1.e-12, "Local thermal impulse adds momentum");
}
void reflection() {
    World w(defaults(AX_ARGON, AX_EMPTY, 3));
    ax_body a{};
    a.position.x = .5 * w.config.box - .026;
    a.velocity.x = .01;
    w.replace(&a, 1);
    w.bath(0, 0);
    w.advance(1);
    check(w.v[0].x == -.01 && std::abs((w.x[0].x - a.position.x) + .028) < 1.e-12, "Specular reflection");
    w.box(w.config.box, AX_PERIODIC, false);
    w.replace(&a, 1);
    w.advance(1);
    check(w.v[0].x == .01 && std::abs(w.x[0].x - a.position.x - .08 + w.config.box) < 1.e-12,
          "Periodic seam");
}
} // namespace
int main() {
    try {
        for (auto kind : {AX_ARGON, AX_WATER, AX_SILICON}) {
            gradient(kind);
            nve(kind);
            checkpoint(kind);
        }
        reflection();
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
