#pragma once
#include "press.hpp"
#include <memory>

namespace vacuum {
using namespace layers;
constexpr double mass = 2 * 1.00782503223 * amu;
constexpr double kineticScale = mass / kb; // K per (angstrom/fs)^2

// Odd-extension radial convolution of the SG pair potential with the
// relative density N(0, 2 sigma^2 I). Keep both the value and derivative
// of the *same* smooth potential. No cell shifts, cutoff or bulk tail.
class Packet {
    static constexpr double table[] = {
#include "sg.inc"
    };
    static_assert(std::size(table) == 15401);
    static constexpr int radius = 2400, end = 8000;
    static constexpr double h = .0025;
    struct Knot { double u, g; };
    std::array<Knot, end + 1> nodes;
    double a6, a8;

  public:
    const double sigma;
    // Kinetic energy of the normalized 3D orbital, over and above translation.
    double localization() const { return 3 * layers::lambda / (4 * sigma * sigma); }

    static double raw(double r) {
        const double x = r / .529177210544;
        const double rep = std::exp(1.713 - 1.5671 * x - .00993 * x * x);
        if (x < .25)
            return 315775.0248 * rep;
        const double y = 1. / x, z = y * y, damp = std::max(0., 8.248 * y - 1.);
        const double tail = z * z * z * (12.14 + z * (215.2 + y * (4813.9 * y - 143.1)));
        return 315775.0248 * (rep - std::exp(-damp * damp) * tail);
    }

    explicit Packet(double width) : sigma(width) {
        require(between(sigma, .25, .48), "Use a packet width between 0.25 and 0.48 angstrom");
        std::vector<double> odd(2 * end + 2 * radius + 1), w(2 * radius + 1), dw(w.size());
        for (int i = -radius; i <= 2 * end + radius; ++i) {
            const int j = std::abs(i);
            odd[i + radius] = h * i * (j >= 600 && j <= 16000 ? table[j - 600] : raw(h * j));
        }
        for (int j = -radius; j <= radius; ++j) {
            const double x = h * j;
            w[j + radius] = std::exp(-sq(x / (2 * sigma))) * (h / (2 * std::sqrt(pi) * sigma));
            dw[j + radius] = x * w[j + radius] / (2 * sigma * sigma);
        }
        for (int i = 0; i <= end; ++i) {
            double u = 0, g = 0;
            for (int j = 0; j <= 2 * radius; ++j) {
                u += w[j] * odd[2 * i + j];
                g += dw[j] * odd[2 * i + j];
            }
            const double r = 2 * h * i;
            nodes[i] = i == 0 ? Knot{g, 0} : Knot{u / r, (g - u / r) / r};
        }
        const Knot k = nodes.back();
        a8 = -.5 * (40 * k.g + 6 * k.u);
        a6 = k.u - a8;
    }

    // g = (dW/dr)/r in K/angstrom^2. The analytic tail matches at 40 A.
    double pair(double r2, double &g) const {
        if (r2 >= 1600) {
            const double z = 1600 / r2, w = z * z * z;
            g = -w * (6 * a6 + 8 * a8 * z) / r2;
            return w * (a6 + a8 * z);
        }
        constexpr double inv = 1 / (2 * h);
        const double r = std::sqrt(r2), x = r * inv;
        const int i = std::min(int(x), end - 1);
        const double y = x - i;
        const Knot l = nodes[i], b = nodes[i + 1];
        const double m = l.g / inv, n = b.g / inv;
        const double q = 3 * (b.u - l.u) - 2 * m - n, t = 2 * (l.u - b.u) + m + n;
        g = i == 0 ? (2 * q + 3 * t * y) * inv * inv : inv * (m + y * (2 * q + 3 * t * y)) / r;
        return l.u + y * (m + y * (q + y * t));
    }
};

inline Vec mean(const Sites &values) {
    Vec c{};
    for (Vec v : values)
        c += v;
    return c * (1. / count);
}
inline Vec vectorProduct(Vec a, Vec b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

struct State {
    Sites r{}, v{};
    double time = 0, heat = 0, work = 0;
    double kinetic(Vec vc = {}) const {
        double k = 0;
        for (Vec a : v)
            k += length2(a - vc);
        return .5 * kineticScale * k;
    }
    Vec spin() const {
        Vec center = mean(r), vc = mean(v), l{};
        for (int i = 0; i < count; ++i)
            l += vectorProduct(r[i] - center, v[i] - vc);
        return l;
    }
    double radius() const {
        const Vec c = mean(r);
        double s = 0;
        for (Vec a : r)
            s += length2(a - c);
        return std::sqrt(s / count);
    }
    int outer() const {
        const Vec c = mean(r);
        int k = 0;
        for (int i = 1; i < count; ++i)
            if (length2(r[i] - c) > length2(r[k] - c))
                k = i;
        return k;
    }
};

struct Body : State {
    std::shared_ptr<const Packet> potential;
    Sites f{}; // K/angstrom
    double U = 0;
    explicit Body(const State &state, std::shared_ptr<const Packet> kernel)
        : State(state), potential(std::move(kernel)) { forces(); }
    double total() const { return kinetic() + count * potential->localization() + U; }
    double balance() const { return total() - heat - work; }
    void forces() {
        f.fill({});
        U = 0;
        for (int i = 1; i < count; ++i) {
            Vec a{};
            for (int j = 0; j < i; ++j) {
                const Vec d = r[i] - r[j];
                double g;
                U += potential->pair(length2(d), g);
                a -= d * g;
                f[j] += d * g;
            }
            f[i] = a;
        }
    }
    void damp(double factor) {
        const Vec vc = mean(v);
        const double k = kinetic();
        for (auto &a : v)
            a = vc + (a - vc) * factor;
        heat += kinetic() - k;
    }
    void step(double dt, double tau = 0.) {
        const double factor = tau > 0 ? std::exp(-.5 * dt / tau) : 1.;
        if (tau > 0)
            damp(factor);
        const double kick = .5 * dt / kineticScale;
        for (int i = 0; i < count; ++i) {
            v[i] += f[i] * kick;
            r[i] += v[i] * dt;
        }
        forces();
        for (int i = 0; i < count; ++i)
            v[i] += f[i] * kick;
        if (tau > 0)
            damp(factor);
        time += dt;
    }
    void impulse(int i, Vec dv) {
        require(i >= 0 && i < count && finite(dv), "Invalid impulse");
        const double k = kinetic();
        v[i] += dv;
        work += kinetic() - k;
    }
};

struct Structure {
    std::array<int, count> id{}, size{}, degree{};
    int largest = 0, clusters = 0, edges = 0;
    int root(int i) const {
        while (id[i] != i)
            i = id[i];
        return i;
    }
    explicit Structure(const Sites &r, double link = 5.5) {
        for (int i = 0; i < count; ++i) {
            id[i] = i;
            for (int j = 0; j < i; ++j)
                if (length2(r[i] - r[j]) <= sq(link)) {
                    id[root(i)] = root(j);
                    ++degree[i];
                    ++degree[j];
                    ++edges;
                }
        }
        for (int i = 0; i < count; ++i) {
            id[i] = root(i);
            if (++size[id[i]] == 1)
                ++clusters;
            if (size[id[i]] > size[largest])
                largest = id[i];
        }
    }
    int biggest() const { return size[largest]; }
};
} // namespace vacuum
