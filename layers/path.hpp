#pragma once
#include "cell.hpp"
namespace layers {
// The same imaginary-time moves can operate on a periodic cell or on
// unwrapped coordinates. Only Cell permits fields and volume moves.
template <class Boundary> struct Polymer {
    static constexpr int limit = 256;
    using Row = std::array<double, count>;
    using Matrix = std::array<Row, count>;
    Random rng;
    Boundary box;
    std::vector<Sites> positions;
    std::vector<Matrix> cache;
    std::vector<Row> updates;
    std::array<Vec, limit> next;
    double T;
    double amplitudeK = 0.; // Optional external layer field for the classical search only.
    uint64_t sweeps = 0, moves = 0, accepted = 0, bridges = 0, replaced = 0, trials = 0, changes = 0,
             limited = 0;

    Polymer(Boundary cell, const Sites &sites, int P, double temperature, u64 seed) : rng{seed}, box(cell) {
        require(P > 0 && P <= limit && std::has_single_bit(unsigned(P)), "Invalid number of slices");
        prepare(temperature);
        positions.assign(P, sites);
        cache.resize(P);
        updates.resize(P);
        reset();
    }
    void prepare(double t) {
        require(between(t, 3., 120.), "Bath temperature outside 3..120 K");
        T = t;
        sweeps = moves = accepted = bridges = replaced = trials = changes = limited = 0;
    }
    int beads() const { return int(positions.size()); }
    void reset() {
        for (int b = 0; b < beads(); b++)
            for (int i = 1; i < count; i++)
                for (int j = 0; j < i; j++) {
                    auto u = box.pair(positions[b][i] - positions[b][j]);
                    require(u < 1.e10, "Overlapping centres");
                    cache[b][i][j] = cache[b][j][i] = u;
                }
    }
    Vec center(int i) const {
        Vec x{};
        for (const auto &b : positions)
            x += b[i];
        return x * (1. / beads());
    }
    Sites centres() const {
        Sites r{};
        for (int i = 0; i < count; i++)
            r[i] = center(i);
        return r;
    }
    double energy() const {
        double v = 0;
        for (auto &m : cache)
            for (int i = 1; i < count; ++i)
                for (int j = 0; j < i; ++j)
                    v += m[i][j];
        return v / (count * beads()) + box.tail;
    }
    bool attempt(int id, int first, int length) {
        double d = 0;
        const int P = beads();
        for (int b = 0; b < length; b++) {
            const int s = (first + b) & (P - 1);
            if constexpr (std::is_same_v<Boundary, Cell>) {
                if (amplitudeK != 0.) {
                    const double kz = 2 * pi * planes / box.L.z;
                    d += amplitudeK * (std::cos(kz * positions[s][id].z) - std::cos(kz * next[b].z));
                }
            }
            for (int j = 0; j < count; ++j)
                if (id != j) {
                    double v = box.pair(next[b] - positions[s][j]);
                    if (v > 1.e10)
                        return false;
                    d += v - cache[s][id][j];
                    updates[b][j] = v;
                }
        }
        if (d > 0 && d >= -P * T * std::log(rng.uniform()))
            return false;
        for (int b = 0; b < length; b++) {
            const int s = (first + b) & (P - 1);
            positions[s][id] = next[b];
            for (int j = 0; j < count; ++j)
                if (id != j)
                    cache[s][id][j] = cache[s][j][id] = updates[b][j];
        }
        return true;
    }
    // Double the imaginary-time grid, keeping all original beads.
    // Midpoints start from free bridges, then require equilibration.
    void refine() {
        const int P = beads();
        require(P >= 8 && P <= limit / 2, "Refinement needs 8..128 slices");
        std::vector<Sites> result(2 * P);
        for (int b = 0; b < P; b++) {
            result[2 * b] = positions[b];
            for (int i = 0; i < count; i++) {
                auto mid = (positions[b][i] + positions[(b + 1) % P][i]) * .5;
                bool ok = false;
                for (int rep = 0; rep < 1024 && !ok; rep++) {
                    Vec v = mid + rng.thermal() * std::sqrt(.5 * lambda / (P * T));
                    ok = true;
                    for (int j = 0; j < i && ok; j++)
                        ok = length2(box.fold(v - result[2 * b + 1][j])) > sq(1.65);
                    if (ok)
                        result[2 * b + 1][i] = v;
                }
                require(ok, "Bridge initialization failed");
            }
        }
        positions.swap(result);
        cache.resize(2 * P);
        updates.resize(2 * P);
        reset();
        prepare(T);
    }
    std::vector<Sites> proposed;
    std::vector<Matrix> trial;
    double logVolume(double rho, double pressure) {
        // Move only centroids. The displacement leaves all free-chain
        // terms unchanged and gives a Jacobian exponent of N in volume.
        double scale = std::cbrt(box.density / rho);
        Cell dst(box.L * scale);
        Sites delta;
        for (int i = 0; i < count; i++)
            delta[i] = center(i) * (scale - 1.);
        const int P = beads();
        proposed.resize(P);
        trial.resize(P);
        double dU = 0;
        for (int b = 0; b < P; b++) {
            for (int i = 0; i < count; i++) {
                auto &r = proposed[b];
                r[i] = positions[b][i] + delta[i];
                for (int j = 0; j < i; j++) {
                    double v = dst.pair(r[i] - r[j]);
                    if (v > 1.e10)
                        return -std::numeric_limits<double>::infinity();
                    dU += v - cache[b][i][j];
                    trial[b][i][j] = trial[b][j][i] = v;
                }
            }
        }
        dU = dU / P + count * (dst.tail - box.tail);
        const double work = pressure * count * (1. / rho - 1. / box.density) / 13.80649;
        return (count + 1) * std::log(box.density / rho) - (dU + work) / T;
    }
    void isobaric(double pressure, double width = .025) {
        require(amplitudeK == 0., "Cannot change volume under an external field");
        sweep();
        ++trials;
        double rho = box.density * std::exp(width * (2 * rng.uniform() - 1));
        if (!between(rho, .018, .036)) {
            ++limited;
            return;
        }
        double alpha = logVolume(rho, pressure);
        if (alpha >= 0 || std::log(rng.uniform()) < alpha) {
            ++changes;
            box = Cell(box.L * std::cbrt(box.density / rho));
            positions.swap(proposed);
            cache.swap(trial);
        }
    }
    double radius() const {
        double g = 0.;
        auto c = centres();
        for (const auto &b : positions)
            for (int i = 0; i < count; i++)
                g += length2(b[i] - c[i]);
        return std::sqrt(g / (count * beads()));
    }
    double kinetic() const {
        auto c = centres();
        double v = 0;
        for (const auto &b : positions)
            for (int i = 1; i < count; i++)
                for (int j = 0; j < i; j++) {
                    Vec delta = b[i] - b[j], gradient{};
                    box.template pair<true>(delta, &gradient);
                    v += dot(gradient, delta - (c[i] - c[j]));
                }
        return 1.5 * T + v / (2 * count * beads());
    }
    void sweep() {
        const int P = beads();
        int segment = 2;
        while (segment < P && segment / (T * P) < .017)
            segment *= 2;
        double amplitude = .153 * std::sqrt(T);
        for (int i = 0; i < count; i++) {
            const Vec move = rng.cube() * amplitude;
            for (int b = 0; b < P; b++)
                next[b] = positions[b][i] + move;
            if (P == 1)
                next[0] = box.fold(next[0]);
            ++moves;
            if (attempt(i, 0, P))
                ++accepted;
            if (P == 1)
                continue;
            const int span = segment > 2 && rng.uniform() < .32 ? segment / 2 : segment;
            const int offset = int(P * rng.uniform());
            for (int a = 0; a < P; a += span) {
                const int start = (offset + a) & (P - 1);
                Vec p = positions[start][i], end = positions[(start + span) & (P - 1)][i];
                for (int k = 1; k < span; k++) {
                    double ratio = 1. / (span - k + 1);
                    p += (end - p) * ratio + rng.thermal() * std::sqrt(2 * lambda * (1 - ratio) / (T * P));
                    next[k - 1] = p;
                }
                ++bridges;
                if (attempt(i, start + 1, span - 1))
                    ++replaced;
            }
            const auto v = center(i), d = box.fold(v) - v;
            if (length2(d) > 0)
                for (int b = 0; b < P; ++b) {
                    positions[b][i] += d;
                    for (int j = 0; j < count; ++j)
                        if (i != j)
                            cache[b][i][j] = cache[b][j][i] = box.pair(positions[b][i] - positions[b][j]);
                }
        }
        ++sweeps;
    }
};
using Chain = Polymer<Cell>;
} // namespace layers
