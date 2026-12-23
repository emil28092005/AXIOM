#include "sim.hpp"
#include <numeric>
namespace ax {
namespace {
// Real spherical harmonics with a common normalization sqrt(4*pi/(2*l+1)).
// With this convention the Euclidean norm of their average is q_l.
using Harmonic = std::array<double, 13>;
template <int L> Harmonic direction(Vec u) {
    constexpr auto scale = [] {
        std::array<double, L + 1> a{};
        a[0] = 1;
        double r = 2;
        for (int m = 1; m <= L; m++) {
            r /= double((L + m) * (L - m + 1));
            // constexpr Newton iteration (C++20 lacks constexpr sqrt).
            double s = 1;
            for (int i = 0; i < 30; i++)
                s = .5 * (s + r / s);
            a[m] = s;
        }
        return a;
    }();
    Harmonic y{};
    double re = 1, im = 0;
    for (int m = 0; m <= L; m++) {
        double p = 1, q = 0;
        for (int k = m + 1; k <= L; k++) {
            double next = ((2 * k - 1) * u.z * p - (k + m - 1) * q) / (k - m);
            q = p;
            p = next;
        }
        if (!m)
            y[0] = p;
        else {
            y[2 * m - 1] = re * p * scale[m];
            y[2 * m] = im * p * scale[m];
        }
        double a = (2 * m + 1) * (im * u.y - re * u.x);
        im = -(2 * m + 1) * (im * u.x + re * u.y);
        re = a;
    }
    return y;
}
double similarity(const Harmonic &a, const Harmonic &b) {
    return std::inner_product(a.begin(), a.end(), b.begin(), 0.);
}
struct Components {
    std::vector<u32> parent, size;
    Components(u32 n) : parent(n), size(n, 1) { std::iota(parent.begin(), parent.end(), 0); }
    u32 root(u32 p) {
        while (parent[p] != p) {
            parent[p] = parent[parent[p]];
            p = parent[p];
        }
        return p;
    }
    void merge(u32 i, u32 j) {
        i = root(i);
        j = root(j);
        if (i == j)
            return;
        if (size[i] < size[j])
            std::swap(i, j);
        parent[j] = i;
        size[i] += size[j];
    }
};
} // namespace
double centroidQ6(const Vec *positions, double box) {
    constexpr int n = 32;
    Harmonic global{};
    auto nearest = [&](double u) { return u - box * std::nearbyint(u / box); };
    for (int i = 0; i < n; ++i) {
        std::array<Vec, n - 1> directions;
        int w = 0;
        for (int j = 0; j < n; ++j)
            if (i != j) {
                Vec v = positions[i] - positions[j];
                directions[w++] = {nearest(v.x), nearest(v.y), nearest(v.z)};
            }
        std::partial_sort(directions.begin(), directions.begin() + 12, directions.end(),
                          [](Vec a, Vec b) { return length2(a) < length2(b); });
        for (int j = 0; j < 12; ++j) {
            auto d = directions[j];
            double r = norm(d);
            if (r < 1.e-10)
                continue;
            auto h = direction<6>(d * (1 / r));
            for (int k = 0; k < 13; ++k)
                global[k] += h[k];
        }
    }
    return std::sqrt(similarity(global, global)) / (12 * n);
}
void World::analyze() {
    if (!stale)
        return;
    const u32 n = count();
    stats = {};
    local.assign(n, {});
    auto &s = stats;
    s.count = n;
    s.steps = steps;
    s.time = time;
    s.kinetic = kinetic();
    s.potential = potential;
    s.heat = heat;
    s.work = work;
    if (!n) {
        stale = false;
        return;
    }
    Vec drift = mean();
    s.momentum = drift * (n * config.mass);
    double thermal = 0;
    for (auto u : v)
        thermal += length2(n > 1 ? u - drift : u);
    thermal *= .5 * mass();
    s.temperature = thermal / (1.5 * kb * std::max(n - 1, 1u));
    double volume = config.box * sq(config.box);
    s.pressure_mpa = (2 * thermal + virial) / (3 * volume) * 160217.6634;
    s.density_g_cm3 = config.mass * 1.66053906660 * n / volume;
    if (config.material == AX_HYDROGEN) {
        for (const auto &pair : bonds)
            if (pair.bound) {
                for (u32 i = 0; i < n; ++i)
                    if (id[i] == pair.first || id[i] == pair.second) {
                        local[i] = {1, 0, 1, pair.singlet};
                        ++s.dense;
                    }
                s.order += pair.singlet;
                if (s.domains)
                    s.second = 2;
                s.largest = 2;
                ++s.domains;
            }
        if (s.domains)
            s.order /= s.domains;
        s.coordination = double(s.dense) / n;
        stale = false;
        return;
    }
    bool sw = mat().lambda > 0;
    const double rc2 = sq(mat().sigma * (sw ? 1.38 : 1.425));
    std::vector<Pair> links;
    links.reserve(n * 7);
    std::vector<Harmonic> harmonics(n);
    for (u32 i = 0; i < n; ++i) {
        for (u32 k = graph.offsets[i]; k < graph.offsets[i + 1]; k++) {
            u32 j = graph.ids[k];
            if (i >= j)
                continue;
            Vec d = delta(x[j] - x[i]);
            double rr = length2(d);
            if (rr >= rc2)
                continue;
            Vec u = d * (1 / std::sqrt(rr));
            Harmonic h = sw ? direction<3>(u) : direction<6>(u);
            for (int a = 0; a < (sw ? 7 : 13); ++a) {
                harmonics[i][a] += h[a];
                harmonics[j][a] += sw ? -h[a] : h[a];
            }
            ++local[i].neighbors;
            ++local[j].neighbors;
            links.push_back({i, j});
        }
    }
    for (u32 i = 0; i < n; i++) {
        auto &h = harmonics[i];
        auto &o = local[i];
        double r = std::sqrt(similarity(h, h));
        if (o.neighbors && r > 1.e-12) {
            o.q = r / o.neighbors;
            for (auto &a : h)
                a /= r;
        } else
            h = {};
        o.dense = o.neighbors >= (sw ? 3u : 5u);
        s.dense += o.dense;
        if (o.dense)
            s.order += o.q;
    }
    if (s.dense)
        s.order /= s.dense;
    s.coordination = 2. * links.size() / n;
    Components cc(n);
    std::vector<int> correlated(n);
    for (auto [i, j] : links) {
        if (!local[i].dense || !local[j].dense)
            continue;
        cc.merge(i, j);
        double bond = similarity(harmonics[i], harmonics[j]);
        if (sw ? bond < -.8 : bond > .7) {
            ++correlated[i];
            ++correlated[j];
        }
    }
    for (u32 i = 0; i < n; ++i) {
        auto &o = local[i];
        // Local structural indicator, independent of kinetic temperature.
        o.ordered =
            sw ? (o.neighbors == 4 && correlated[i] >= 3 && o.q > .6) : (correlated[i] >= 6 && o.q > .3);
        s.ordered += o.ordered;
        if (o.dense && cc.root(i) == i) {
            u32 k = cc.size[i];
            s.domains++;
            if (k > s.largest) {
                s.second = s.largest;
                s.largest = k;
            } else if (k > s.second)
                s.second = k;
        }
    }
    stale = false;
}
void World::rdf(double radius, std::span<double> line) const {
    require(radius > 0 && radius <= .5 * config.box && !line.empty() && line.size() <= 16384,
            "Invalid RDF grid");
    std::fill(line.begin(), line.end(), 0.);
    u32 n = count();
    if (n < 2)
        return;
    const double dx = radius / line.size();
    require(dx > 1.e-8, "RDF bins are too small");
    for (u32 i = 0; i < n; ++i)
        for (u32 j = 0; j < i; ++j) {
            double r2 = length2(delta(x[j] - x[i]));
            if (r2 >= radius * radius)
                continue;
            size_t k = size_t(std::sqrt(r2) / dx);
            if (k < line.size())
                line[k] += 2;
        }
    double v = config.box * sq(config.box);
    for (size_t i = 0; i < line.size(); ++i)
        line[i] *= v / (n * double(n - 1) * (4 * pi / 3) * dx * sq(dx) * (3 * i * (i + 1) + 1));
}
} // namespace ax
