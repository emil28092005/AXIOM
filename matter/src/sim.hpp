#pragma once
#include "axiom.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>
#include <string>
#include <span>
#include <numbers>

namespace ax {
using Vec = ax_vec;
using u32 = uint32_t;
using u64 = uint64_t;
constexpr double kb = 8.617333262145e-5, amu = 103.64269652680505;
constexpr double pi = std::numbers::pi_v<double>;
constexpr double sq(double x) {
    return x * x;
}
inline Vec operator+(Vec a, Vec b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Vec operator-(Vec a, Vec b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Vec operator*(Vec a, double s) {
    return {a.x * s, a.y * s, a.z * s};
}
inline Vec &operator+=(Vec &a, Vec b) {
    return a = a + b;
}
inline Vec &operator-=(Vec &a, Vec b) {
    return a = a - b;
}
inline Vec &operator*=(Vec &a, double s) {
    return a = a * s;
}
inline double dot(Vec a, Vec b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline double length2(Vec a) {
    return dot(a, a);
}
inline double norm(Vec a) {
    return std::sqrt(length2(a));
}
inline bool finite(Vec v) {
    return std::isfinite(length2(v));
}
inline double extent(Vec a) {
    return std::max({std::abs(a.x), std::abs(a.y), std::abs(a.z)});
}
inline bool between(double x, double a, double b) {
    return a <= x && x <= b;
}
struct Fault : std::runtime_error {
    int code;
    Fault(int c, const char *s) : std::runtime_error(s), code(c) {}
};
inline void require(bool test, const char *what, int code = AX_INVALID) {
    if (!test)
        throw Fault(code, what);
}
struct Random {
    u64 state = 0;
    u64 next() {
        u64 z = (state += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }
    double uniform() { return (double(next() >> 12) + 0.5) * 0x1p-52; }
    double normal() {
        // Fix draw order across compilers. Operand evaluation order of *
        // is not specified by C++.
        double radial = uniform(), angle = uniform();
        return std::sqrt(-2 * std::log(radial)) * std::cos(2 * pi * angle);
    }
    Vec thermal() { return {normal(), normal(), normal()}; }
    Vec cube() { return {uniform() - .5, uniform() - .5, uniform() - .5}; }
};
struct Radial {
    double value, slope, angle, gradient;
};
const ax_properties &properties(u32 type);
ax_config defaults(u32 type, u32 layout, u32 n);
void validate(const ax_config &c);
double centroidQ6(const Vec *positions, double box);
void inventory(const ax_plasma &gas);
ax_rates rates(const ax_plasma &gas, const ax_radiation &light);
ax_transition transition(ax_plasma &gas, const ax_radiation &light);
struct Pair {
    u32 i, j;
};
struct Edge {
    u32 j;
    Vec unit;
    double inv, g, dg;
};
struct Local {
    u32 neighbors = 0, ordered = 0, dense = 0;
    double q = 0;
};
struct CellCache {
    std::vector<Vec> ref;
    std::vector<u32> offsets, ids;
    std::vector<int> head, next;
    double skin = 0;
    void clear() {
        ref.clear();
        offsets.clear();
        ids.clear();
    }
};
struct SiteState {
    std::vector<Vec> x, v;
    std::vector<u32> id;
    u32 nextId = 1;
    ax_config config{};
    Random rng;
    u64 steps = 0;
    double time = 0, heat = 0, work = 0;
};
class World : public SiteState {
  public:
    std::vector<Vec> f;
    std::vector<ax_hpair> bonds;
    std::vector<Local> local;
    double potential = 0, virial = 0;
    ax_stats stats{};
    CellCache graph;
    bool stale = true;
    explicit World(ax_config c);
    World() = default;
    const ax_properties &mat() const { return properties(config.material); }
    u32 count() const { return static_cast<u32>(x.size()); }
    double mass() const { return config.mass * amu; }
    Vec delta(Vec a) const {
        if (config.boundary == AX_PERIODIC) {
            double L = config.box;
            auto shift = [L](double z) { return z > L * .5 ? z - L : (z < -L * .5 ? z + L : z); };
            return {shift(a.x), shift(a.y), shift(a.z)};
        }
        return a;
    }
    double kinetic() const;
    Vec mean() const;
    void neighbors();
    void force();
    void advance(u32 n);
    void bath(double target, double tau);
    void box(double size, u32 boundary, bool scale);
    u32 apply(const ax_brush &b);
    void replace(const ax_body *sites, u32 n);
    void updateSites(const ax_body *sites, u32 n);
    void analyze();
    void rdf(double radius, std::span<double> line) const;
    std::vector<uint8_t> save() const;
    static World load(std::span<const uint8_t> bytes);
    void resetForces() {
        graph.clear();
        force();
    }
    void restore(const SiteState &s) {
        static_cast<SiteState &>(*this) = s;
        resetForces();
    }

  private:
    void hydrogen();
    void thermalize(double t);
    void thermostat(double dt);
    void initCloud();
    void initLattice();
    void tick(double dt);
    void hydrogenBox(double dt);
    void add(Vec p, Vec velocity);
    u32 change(const ax_brush &b);
    std::vector<Edge> edges;
};
} // namespace ax
