#include "sim.hpp"
namespace ax {
namespace {
constexpr Radial table[] = {
#include "radial.inc"
};
static_assert(std::size(table) == 2 * 8961);

struct Value {
    double u, d;
};
// Differentiate the interpolating polynomial itself. Interpolating forces
// independently would give two subtly incompatible Hamiltonians.
inline Value hermite(double a, double da, double b, double db, double t) {
    constexpr double ds = 1. / 1024;
    const double m = da * ds, n = db * ds;
    const double k = 3 * (b - a) - 2 * m - n, l = 2 * (a - b) + m + n;
    return {a + t * (m + t * (k + t * l)), (m + t * (2 * k + 3 * t * l)) * 1024.};
}
template <bool SW> inline Radial lookup(double s) {
    // All callers enforce 0.25 <= s < cutoff^2.
    const double q = s * 1024 - 256;
    int i = std::min(int(q), 8959);
    const double t = q - i;
    const Radial *a = table + (SW ? 8961 : 0) + i;
    auto u = hermite(a[0].value, a[0].slope, a[1].value, a[1].slope, t);
    if constexpr (SW) {
        auto h = hermite(a[0].angle, a[0].gradient, a[1].angle, a[1].gradient, t);
        return {u.u, u.d, h.u, h.d};
    }
    return {u.u, u.d, 0, 0};
}
} // namespace

void World::neighbors() {
    auto &g = graph;
    const u32 n = count();
    if (g.ref.size() == n && g.offsets.size() == n + 1) {
        // Valid while no pair could have closed more than the skin.
        double d1 = 0, d2 = 0;
        for (u32 i = 0; i < n; ++i) {
            double d = length2(delta(x[i] - g.ref[i]));
            if (d > d1) {
                d2 = d1;
                d1 = d;
            } else if (d > d2)
                d2 = d;
        }
        if (std::sqrt(d1) + std::sqrt(d2) < g.skin)
            return;
    }
    const auto &m = mat();
    const double L = config.box;
    const bool wrap = config.boundary == AX_PERIODIC, sw = m.lambda > 0;
    g.skin = m.sigma * (sw ? .32 : .38);
    const double radius = m.cutoff + g.skin, rsq = radius * radius;
    const int k = std::clamp(int(L / radius), 1, 48);
    auto cell = [&](double v) { return std::clamp(int((v / L + .5) * k), 0, k - 1); };
    auto index = [&](int a, int b, int c) { return a + k * (b + k * c); };
    g.head.assign(k * k * k, -1);
    g.next.resize(n);
    for (int i = int(n) - 1; i >= 0; --i) {
        Vec p = x[i];
        require(finite(p) && extent(p) <= L * .5000001, "Site outside box", AX_UNSTABLE);
        int h = index(cell(p.x), cell(p.y), cell(p.z));
        g.next[i] = g.head[h];
        g.head[h] = i;
    }
    // For one or two cells per edge the wrapped stencil contains aliases.
    struct Range {
        int n = 0, v[3] = {};
    };
    std::array<Range, 48> rows{};
    for (int i = 0; i < k; i++) {
        Range &r = rows[i];
        for (int j = i - 1; j <= i + 1; j++) {
            if (!wrap && (j < 0 || j >= k))
                continue;
            int dest = (j + k) % k;
            if (std::find(r.v, r.v + r.n, dest) == r.v + r.n)
                r.v[r.n++] = dest;
        }
    }
    g.ids.clear();
    g.offsets.resize(n + 1);
    g.offsets[0] = 0;
    if (g.ids.capacity() < n * 48)
        g.ids.reserve(n * 48);
    for (u32 i = 0; i < n; i++) {
        Vec p = x[i];
        auto a = rows[cell(p.x)], b = rows[cell(p.y)], c = rows[cell(p.z)];
        for (int Z = 0; Z < c.n; ++Z)
            for (int Y = 0; Y < b.n; ++Y)
                for (int X = 0; X < a.n; ++X) {
                    int h = index(a.v[X], b.v[Y], c.v[Z]);
                    for (int j = g.head[h]; j >= 0; j = g.next[j]) {
                        if (u32(j) == i || (!sw && u32(j) < i))
                            continue;
                        double d = length2(delta(x[j] - p));
                        if (d < rsq) {
                            require(d >= .25 * sq(m.sigma), "Sites overlap", AX_UNSTABLE);
                            g.ids.push_back(u32(j));
                        }
                    }
                }
        g.offsets[i + 1] = u32(g.ids.size());
        // Stable summation order even after checkpoint/restart.
        std::sort(g.ids.begin() + g.offsets[i], g.ids.end());
    }
    g.ref = x;
}
void World::force() {
    if (config.material == AX_HYDROGEN) {
        hydrogen();
        return;
    }
    neighbors();
    const auto &m = mat();
    double inv = 1 / sq(m.sigma), rc2 = sq(m.cutoff);
    f.assign(count(), {});
    potential = virial = 0;
    stale = true;
    auto evaluate = [&]<bool SW, bool PBC>() {
        const double weight = m.epsilon * m.lambda;
        for (u32 i = 0; i < count(); i++) {
            Vec total{}, p = x[i];
            if constexpr (SW)
                edges.clear();
            for (u32 q = graph.offsets[i]; q < graph.offsets[i + 1]; q++) {
                u32 j = graph.ids[q];
                Vec d = x[j] - p;
                if constexpr (PBC)
                    d = delta(d);
                double rr = length2(d);
                if (rr >= rc2)
                    continue;
                double s = rr * inv;
                if (!(s >= .25))
                    throw Fault(AX_UNSTABLE, "Two sites approached within half a sigma");
                Radial pair = lookup<SW>(s);
                if (!SW || i < j) {
                    double slope = 2 * m.epsilon * inv * pair.slope;
                    Vec gradient = d * slope;
                    total += gradient;
                    f[j] -= gradient;
                    potential += m.epsilon * pair.value;
                    virial -= slope * rr;
                }
                if constexpr (SW) {
                    double r = std::sqrt(rr);
                    edges.push_back({j, d * (1 / r), 1 / r, pair.angle, 2 * r * inv * pair.gradient});
                }
            }
            if constexpr (SW) {
                // One term per *unordered* pair of neighbours at this vertex.
                // Project d cos(theta) onto the plane tangent to each bond.
                for (size_t a = 0; a < edges.size(); ++a) {
                    auto &u = edges[a];
                    Vec sum{};
                    for (size_t b = 0; b < a; ++b) {
                        auto &v = edges[b];
                        double c = dot(u.unit, v.unit), h = c + 1. / 3.;
                        double factor = weight * h, common = 2 * factor * u.g * v.g;
                        double du = factor * h * u.dg * v.g, dv = factor * h * u.g * v.dg;
                        potential += .5 * h * common;
                        virial -= du / u.inv + dv / v.inv;
                        Vec da = u.unit * (du - c * common * u.inv) + v.unit * (common * u.inv);
                        Vec db = v.unit * (dv - c * common * v.inv) + u.unit * (common * v.inv);
                        f[v.j] -= db;
                        total += db;
                        sum += da;
                    }
                    total += sum;
                    f[u.j] -= sum;
                }
            }
            f[i] += total;
        }
    };
    if (m.lambda > 0) {
        if (config.boundary == AX_PERIODIC)
            evaluate.template operator()<true, true>();
        else
            evaluate.template operator()<true, false>();
    } else {
        if (config.boundary == AX_PERIODIC)
            evaluate.template operator()<false, true>();
        else
            evaluate.template operator()<false, false>();
    }
}
} // namespace ax
