#pragma once
#include "cell.hpp"

// Cayley propagation of the free periodic spring system. All quantities in
// this file are in angstroms and femtoseconds. See Korol et al. (2019).
namespace response {
using namespace layers;
using Paths = std::vector<Sites>;
struct FreeRing {
    int p;
    double h, omega2, alpha;
    std::vector<double> inverse, sub, correction;
    Paths mid;

    // Solve the cyclic tridiagonal system for the midpoint velocities.
    // Write I + alpha L as B + alpha u u^T where B has open ends and
    // u = (1,0,...,-1). The rank-one correction is constant for every
    // molecule and step. No FFT, dense matrix, or iterative tolerance.
    FreeRing(int n, double omega, double step)
        : p(n), h(step), omega2(omega * omega), alpha(sq(.5 * h * omega)), inverse(p), sub(p),
          correction(p), mid(p) {
        require(p >= 2 && p <= 256, "Invalid free path length");
        const double edge = 1. + alpha;
        inverse[0] = 1. / edge;
        for (int j = 1; j < p; j++) {
            sub[j] = alpha * inverse[j - 1];
            inverse[j] = 1. / ((j == p - 1 ? edge : 1. + 2. * alpha) - sub[j] * alpha);
        }
        correction[0] = 1.;
        correction[p - 1] = -1.;
        for (int j = 1; j < p; j++)
            correction[j] += correction[j - 1] * sub[j];
        correction.back() *= inverse.back();
        for (int j = p - 2; j >= 0; --j)
            correction[j] = (correction[j] + alpha * correction[j + 1]) * inverse[j];
        const double scale = alpha / (1. + alpha * (correction.front() - correction.back()));
        for (auto &v : correction)
            v *= scale;
    }
    void advance(Paths &r, Paths &v) {
        const double k = .5 * h * omega2;
        for (int j = 0; j < p; j++) {
            const auto &left = r[j ? j - 1 : p - 1];
            const auto &right = r[j + 1 == p ? 0 : j + 1];
            const auto &prev = mid[j ? j - 1 : 0];
            for (int i = 0; i < count; i++) {
                Vec rhs = v[j][i] + ((left[i] - r[j][i]) + (right[i] - r[j][i])) * k;
                mid[j][i] = j ? rhs + prev[i] * sub[j] : rhs;
            }
        }
        for (auto &v : mid.back())
            v *= inverse.back();
        for (int j = p - 2; j >= 0; --j)
            for (int i = 0; i < count; i++)
                mid[j][i] = (mid[j][i] + mid[j + 1][i] * alpha) * inverse[j];
        Sites delta;
        for (int i = 0; i < count; i++)
            delta[i] = mid.front()[i] - mid.back()[i];
        for (int j = 0; j < p; j++)
            for (int i = 0; i < count; i++) {
                Vec s = mid[j][i] - delta[i] * correction[j];
                r[j][i] += s * h;
                v[j][i] = s * 2. - v[j][i];
            }
    }
};
} // namespace response
