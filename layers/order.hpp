#pragma once
#include "cell.hpp"

namespace layers {
enum class Phase : unsigned char { other, fcc, hcp };
struct Local {
    Phase phase = Phase::other;
    double gap = 0, radius = 0;
    std::array<int, 12> id{};
    std::array<Vec, 12> offset{};
    std::array<unsigned, 12> bonds{};
    std::array<int, 12> signature{};
};
struct Neighbor {
    double r2;
    int id;
    Vec offset;
    bool operator<(const Neighbor &v) const { return r2 < v.r2 || (r2 == v.r2 && id < v.id); }
};
inline Local shell(Vec L, const Sites &points, int i) {
    std::array<Neighbor, count - 1> near;
    int len = 0;
    for (int j = 0; j < count; j++)
        if (i != j) {
            Vec d = image(points[j] - points[i], L);
            near[len++] = {length2(d), j, d};
        }
    std::partial_sort(near.begin(), near.begin() + 13, near.end());
    const double limit = near[12].r2;
    if (limit >= .25 * sq(std::min({L.x, L.y, L.z}))) {
        // Extra images can change the first thirteen radii when the
        // distribution is very uneven; never count a self image.
        std::vector<Neighbor> items(near.begin(), near.end());
        for (const auto &a : near) {
            if (a.r2 > limit)
                continue;
            for (double x : {0., L.x, -L.x})
                for (double y : {0., L.y, -L.y})
                    for (double z : {0., L.z, -L.z}) {
                        if (!x && !y && !z)
                            continue;
                        Vec d = a.offset + Vec{x, y, z};
                        double r = length2(d);
                        if (r <= limit)
                            items.push_back({r, a.id, d});
                    }
        }
        std::partial_sort(items.begin(), items.begin() + 13, items.end());
        std::copy_n(items.begin(), 13, near.begin());
    }
    Local v{};
    for (int j = 0; j < 12; j++) {
        v.id[j] = near[j].id;
        v.offset[j] = near[j].offset;
        v.radius += std::sqrt(near[j].r2);
    }
    v.radius *= (1 + std::sqrt(2.)) / 24.;
    v.gap = std::sqrt(near[12].r2) - std::sqrt(near[11].r2);
    const double rr = sq(v.radius);
    for (int j = 0; j < 12; j++)
        for (int k = 0; k < j; k++) {
            if (near[j].r2 < rr && length2(v.offset[j] - v.offset[k]) < rr) {
                v.bonds[j] |= 1u << k;
                v.bonds[k] |= 1u << j;
            }
        }
    if (near[11].r2 >= rr || near[12].r2 < rr)
        return v;
    int n421 = 0, n422 = 0;
    for (int j = 0; j < 12; j++) {
        auto common = v.bonds[j];
        if (std::popcount(common) != 4)
            continue;
        int degreeSum = 0, used = 0;
        for (int k = 0; k < 12; k++)
            if ((common >> k) & 1u) {
                int d = std::popcount(v.bonds[k] & common);
                degreeSum += d;
                used += d > 0;
            }
        if (degreeSum == 4 && used == 4) {
            v.signature[j] = 421;
            ++n421;
        }
        if (degreeSum == 4 && used == 3) {
            v.signature[j] = 422;
            ++n422;
        }
    }
    v.phase = n421 == 12 ? Phase::fcc : n421 == 6 && n422 == 6 ? Phase::hcp : Phase::other;
    return v;
}
struct Lattice {
    std::array<Phase, count> state{};
    int fcc = 0, hcp = 0;
    double gap = 0.;
    Lattice(Vec L, const Sites &r) {
        for (int i = 0; i < count; i++) {
            auto local = shell(L, r, i);
            state[i] = local.phase;
            gap += local.gap / count;
            fcc += state[i] == Phase::fcc;
            hcp += state[i] == Phase::hcp;
        }
    }
};
using Index = std::array<int, 3>;
struct Peak {
    Index h{};
    double intensity = 0, magnitude = 0;
};
inline double scatter(Vec L, const Sites &r, Index h) {
    Vec k = parts({double(h[0]), double(h[1]), double(h[2])}, L) * (2 * pi);
    double c = 0, s = 0;
    for (auto p : r) {
        double a = dot(p, k);
        c += std::cos(a);
        s += std::sin(a);
    }
    return (c * c + s * s) / (count * count);
}
inline std::vector<Peak> scan(Vec L, const Sites &r) {
    const double expected = std::sqrt(1.5) / std::cbrt(volume(L) * std::sqrt(2.) / count);
    std::vector<Peak> peaks;
    auto span = [&](double v) { return int(std::floor(1.12 * expected * v)); };
    const int X = span(L.x), Y = span(L.y), Z = span(L.z);
    for (int x = 0; x <= X; x++)
        for (int y = x ? -Y : 0; y <= Y; y++)
            for (int z = x || y ? -Z : 1; z <= Z; z++) {
                const double k = std::sqrt(sq(x / L.x) + sq(y / L.y) + sq(z / L.z));
                if (std::abs(k - expected) > .12 * expected)
                    continue;
                Index h{x, y, z};
                peaks.push_back({h, scatter(L, r, h), 2 * pi * k});
            }
    std::sort(peaks.begin(), peaks.end(), [](auto a, auto b) {
        return a.intensity == b.intensity ? a.h < b.h : a.intensity > b.intensity;
    });
    require(!peaks.empty(), "Empty reciprocal shell");
    return peaks;
}
} // namespace layers
