#pragma once
#include "motion.hpp"
#include <numeric>
#include <complex>
#include <bitset>

namespace layers {
using namespace ax;
constexpr int count = 96, planes = 6, plane = 16;
constexpr double range = 10., lambda = 12.03302473882789;
using Sites = std::array<Vec, count>;
inline double volume(Vec L) {
    return L.x * L.y * L.z;
}
inline Vec product(Vec a, Vec b) {
    return {a.x * b.x, a.y * b.y, a.z * b.z};
}
inline Vec parts(Vec a, Vec b) {
    return {a.x / b.x, a.y / b.y, a.z / b.z};
}
inline Vec dimensions(double rho) {
    // Orthogonal supercell of a triangular layer repeated six times.
    // 4 x 2 rectangular units (16 molecules) per layer.
    require(between(rho, .003, .05), "Density outside model range");
    double a = std::cbrt(std::sqrt(2.) / rho);
    return Vec{4., 2 * std::sqrt(3.), 6 * std::sqrt(2. / 3)} * a;
}
inline Vec image(Vec a, Vec L) {
    return {a.x - L.x * std::nearbyint(a.x / L.x), a.y - L.y * std::nearbyint(a.y / L.y),
            a.z - L.z * std::nearbyint(a.z / L.z)};
}

class Cell {
    static constexpr double table[] = {
#include "sg.inc"
    };
    static_assert(std::size(table) == 15401);
    static constexpr double shift = table[3400];
    template <bool force> static inline double term(double r2, double &derivative) {
        if (r2 <= 2.25)
            return 1.e13;
        const double r = std::sqrt(r2), x = (r - 1.5) * 400;
        const int i = int(x);
        const double y = x - i, a = table[i], b = table[i + 1];
        const double m = i == 0 ? b - a : .5 * (b - table[i - 1]), n = .5 * (table[i + 2] - a);
        const double k = 3 * (b - a) - 2 * m - n, q = 2 * (a - b) + m + n;
        if constexpr (force)
            derivative = 400 * (m + y * (2 * k + 3 * y * q)) / r;
        return a + y * (m + y * (k + y * q)) - shift;
    }

  public:
    Vec L;
    double density, tail;
    explicit Cell(Vec sides) : L(sides), density(count / volume(sides)) {
        require(between(L.x, range, 64.) && between(L.y, range, 64.) && between(L.z, range, 64.),
                "Invalid box");
        static const double tailPerDensity = sgTail(range, shift, 1.);
        tail = tailPerDensity * density;
    }
    Vec fold(Vec p) const { return image(p, L); }
    template <bool force = false> inline double pair(Vec delta, Vec *gradient = nullptr) const {
        // The cutoff does not exceed any period. Only two images per
        // direction can contribute; exclude farther planes before sqrt.
        const Vec a = image(delta, L);
        if constexpr (force)
            *gradient = {};
        if (length2(a) >= range * range)
            return 0;
        double V = 0;
        for (double x : {a.x, a.x - std::copysign(L.x, a.x)}) {
            double x2 = x * x;
            if (x2 >= range * range)
                continue;
            for (double y : {a.y, a.y - std::copysign(L.y, a.y)}) {
                double xy = x2 + y * y;
                if (xy >= range * range)
                    continue;
                for (double z : {a.z, a.z - std::copysign(L.z, a.z)}) {
                    double r2 = xy + z * z;
                    if (r2 < range * range) {
                        double g = 0;
                        V += term<force>(r2, g);
                        if constexpr (force)
                            *gradient += Vec{x, y, z} * g;
                    }
                }
            }
        }
        return V;
    }
    double energy(const Sites &r) const {
        double V = count * tail;
        for (int i = 1; i < count; i++)
            for (int j = 0; j < i; j++)
                V += pair(r[i] - r[j]);
        return V;
    }
};

inline Sites disordered(Vec L, Random &rng) {
    Sites r{};
    for (int i = 0; i < count; ++i) {
        for (int n = 0;; ++n) {
            require(n < 100000, "Failed to prepare random centres");
            Vec x = product(L, rng.cube());
            bool ok = true;
            for (int j = 0; j < i; j++)
                if (length2(image(x - r[j], L)) < sq(2.40)) {
                    ok = false;
                    break;
                }
            if (ok) {
                r[i] = x;
                break;
            }
        }
    }
    return r;
}

inline Sites reference(Vec L, std::string pattern) {
    require(pattern.size() == planes, "Invalid reference motif");
    Sites r{};
    int i = 0;
    for (int z = 0; z < planes; z++) {
        int phase = pattern[z] - 'A';
        require(phase >= 0 && phase <= 2 && pattern[z] != pattern[(z + 1) % planes], "Invalid layer type");
        for (int y = 0; y < 4; y++)
            for (int x = 0; x < 4; x++) {
                Vec u{(x + .5 * (y % 2) + .5 * phase) / 4., (y + phase / 3.) / 4., z / 6.};
                r[i++] = image(product(u, L), L);
            }
    }
    return r;
}

using Complex = std::complex<double>;
inline Complex turn(double a) {
    return std::polar(1., a * 2 * pi);
}
struct Stack {
    double axial = 0, planar = 0, match = 0;
    std::array<int, planes> n{};
    std::array<double, planes> order{}, shift{}, alignment{};
    std::array<int, count> assignment{};
    int hex = 0, cubic = 0;
    std::string pattern;
};

inline Stack analyze(Vec L, const Sites &r) {
    Stack s;
    Complex normal{};
    for (Vec p : r)
        normal += turn(planes * p.z / L.z);
    const double offset = std::arg(normal) / (2 * pi);
    s.axial = std::norm(normal / double(count));
    std::array<std::array<Complex, 3>, planes> ring{};
    for (int i = 0; i < count; i++) {
        Vec p = parts(r[i], L);
        int k = (int(std::lround(planes * p.z - offset)) % planes + planes) % planes;
        s.assignment[i] = k;
        ++s.n[k];
        ring[k][0] += turn(4 * p.y);
        ring[k][1] += turn(4 * p.x - 2 * p.y);
        ring[k][2] += turn(-4 * p.x - 2 * p.y);
    }
    for (int k = 0; k < planes; k++) {
        for (auto &v : ring[k]) {
            v /= std::max(1, s.n[k]);
            s.order[k] += std::norm(v) / 3;
        }
        s.planar += s.order[k] / planes;
    }
    int phase = 0;
    std::array<int, planes> rotation{};
    for (int k = 0; k < planes; k++) {
        const int j = (k + 1) % planes;
        Complex d = 0;
        for (int a = 0; a < 3; a++)
            d += ring[j][a] * std::conj(ring[k][a]);
        s.shift[k] = std::arg(d) / (2 * pi);
        const int sign = s.shift[k] >= 0 ? 1 : -1;
        s.alignment[k] = (d * turn(-sign / 3.)).real() / 3;
        s.match += s.alignment[k] / planes;
        if (s.axial > .25 && s.n[k] == plane && s.n[j] == plane && s.order[k] > .30 && s.order[j] > .30 &&
            s.alignment[k] > .25 && std::abs(s.shift[k] - sign / 3.) < .10)
            rotation[k] = sign;
        s.pattern += char('A' + phase);
        phase = (phase + 3 + sign) % 3;
    }
    for (int k = 0; k < planes; k++) {
        int code = rotation[k] * rotation[(k + planes - 1) % planes];
        s.hex += code < 0;
        s.cubic += code > 0;
    }
    if (s.hex + s.cubic != planes || phase != 0) {
        s.pattern = "------";
        if (s.hex + s.cubic == planes)
            s.hex = s.cubic = 0;
    }
    return s;
}
} // namespace layers
