#pragma once
#include "path.hpp"
namespace layers {
// A symmetric Metropolis proposal for a classical sample. A uniformly
// placed horizontal slab translates in-plane. The z coordinates don't
// change, so the reverse move selects exactly the same molecules. There is
// no test for lattice type in the transition kernel.
struct Slab {
    double z0 = 0, width = 0;
    Vec step{};
    double delta = 0;
    int affected = 0;
    bool accepted = false;
};
inline Slab trial(Chain &q, double center, double width, Vec step, double uniform) {
    require(q.beads() == 1 && q.amplitudeK == 0. && finite(step) && step.z == 0. &&
                between(center, 0., 1.) && between(width, 0., .5) && uniform > 0 && uniform < 1,
            "Invalid collective proposal");
    const auto L = q.box.L;
    auto &r = q.positions[0];
    Sites target = r;
    std::array<int, count> members{}, outside{};
    int n = 0, m = 0;
    for (int i = 0; i < count; i++) {
        if (std::abs(std::remainder(r[i].z / L.z - center, 1.)) < width * .5) {
            members[n++] = i;
            target[i] = image(r[i] + step, L);
            target[i].z = r[i].z;
        } else
            outside[m++] = i;
    }
    Slab s{center, width, step, 0, n, false};
    if (!n || !m)
        return s;
    // Internal distances are preserved. Only interactions across the
    // slab boundary enter the acceptance test.
    for (int a = 0; a < n; a++) {
        int i = members[a];
        for (int b = 0; b < m; b++) {
            int j = outside[b];
            double v = q.box.pair(target[i] - target[j]);
            if (v > 1.e10) {
                s.delta = 1.e13;
                return s;
            }
            s.delta += v - q.cache[0][i][j];
        }
    }
    if (s.delta < -q.T * std::log(uniform)) {
        r = target;
        q.reset();
        s.accepted = true;
    }
    return s;
}
inline Slab glide(Chain &q) {
    const double center = q.rng.uniform(), width = .08 + .37 * q.rng.uniform();
    const double radius = 2.8 * std::sqrt(q.rng.uniform()), angle = 2 * pi * q.rng.uniform();
    return trial(q, center, width, {radius * std::cos(angle), radius * std::sin(angle), 0},
                 q.rng.uniform());
}
} // namespace layers
