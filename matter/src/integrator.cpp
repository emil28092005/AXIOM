#include "sim.hpp"
#include <unordered_map>
namespace ax {
namespace {
double chi2(Random &rng, unsigned nu) {
    // Marsaglia & Tsang gamma(shape=nu/2, scale=2), nu>=2.
    const double d = .5 * nu - 1. / 3, c = 1 / std::sqrt(9 * d);
    for (;;) {
        double x = rng.normal(), q = 1 + c * x;
        if (q <= 0)
            continue;
        double v = q * q * q, u = rng.uniform();
        if (u < 1 - .0331 * sq(sq(x)) || std::log(u) < .5 * x * x + d * (1 - v + std::log(v)))
            return 2 * d * v;
    }
}
} // namespace
double World::kinetic() const {
    double s = 0;
    for (Vec w : v)
        s += length2(w);
    return .5 * mass() * s;
}
Vec World::mean() const {
    Vec sum{};
    for (Vec w : v)
        sum += w;
    return count() ? sum * (1. / count()) : sum;
}
void World::add(Vec p, Vec velocity) {
    require(nextId > 0 && nextId < UINT32_MAX && count() < AX_MAX_COUNT, "Particle capacity reached",
            AX_FULL);
    x.push_back(p);
    v.push_back(velocity);
    id.push_back(nextId++);
}
void World::thermalize(double t) {
    if (!count())
        return;
    for (auto &u : v)
        u = rng.thermal();
    if (count() > 1) {
        Vec shift = mean();
        for (auto &u : v)
            u -= shift;
    }
    const double factor = std::sqrt(1.5 * std::max(1u, count() - 1) * kb * t / kinetic());
    for (auto &u : v)
        u *= factor;
}
void World::initCloud() {
    // Rejection sampling with a hard initial separation, no lattice.
    double r = config.material == AX_HYDROGEN ? 1.72 : mat().sigma * (mat().lambda > 0 ? 1.06 : 1.0),
           L = config.box;
    u32 n = config.count;
    require(n * sq(r / L) * r / L < .49, "Too dense for an uncorrelated cloud");
    const int k = std::max(1, int(L / r));
    std::unordered_map<u64, std::vector<u32>> cells;
    auto index = [&](int a, int b, int c) {
        return u64((a + k) % k) + u64(k) * (u64((b + k) % k) + u64(k) * u64((c + k) % k));
    };
    auto cell = [&](double z) { return std::clamp(int((z / L + .5) * k), 0, k - 1); };
    for (u32 trial = 0; count() < n && trial < 50 * n + 500; trial++) {
        Vec p = rng.cube() * L;
        int a = cell(p.x), b = cell(p.y), c = cell(p.z);
        bool ok = true;
        for (int i = a - 1; i <= a + 1 && ok; i++)
            for (int j = b - 1; j <= b + 1 && ok; j++)
                for (int z = c - 1; z <= c + 1 && ok; z++) {
                    auto it = cells.find(index(i, j, z));
                    if (it != cells.end())
                        for (u32 t : it->second)
                            if (length2(delta(x[t] - p)) < r * r) {
                                ok = false;
                                break;
                            }
                }
        if (ok) {
            cells[index(a, b, c)].push_back(count());
            add(p, {});
        }
    }
    require(count() == n, "Could not place all sites, expand the box");
}
void World::initLattice() {
    // FCC conventional cell with optional second sublattice for diamond.
    constexpr Vec motif[] = {{0, 0, 0},       {.5, .5, 0},     {0, .5, .5},     {.5, 0, .5},
                             {.25, .25, .25}, {.75, .75, .25}, {.25, .75, .75}, {.75, .25, .75}};
    const auto &m = mat();
    bool sw = m.lambda > 0, periodic = config.layout == AX_BULK;
    int base = sw ? 8 : 4;
    int N = int(config.count);
    double cell = m.spacing * (sw ? 4 / std::sqrt(3.) : std::sqrt(2.));
    if (periodic) {
        int k = int(std::round(std::cbrt(double(N) / base)));
        require(k > 0 && k * k * k * base == N, "Periodic crystal needs 4k^3 or 8k^3 sites");
        cell = config.box / k;
        require(cell >= (sw ? 2.16 : 1.34) * m.sigma, "Lattice is too compressed");
        for (int i = 0; i < k; i++)
            for (int j = 0; j < k; j++)
                for (int h = 0; h < k; h++)
                    for (int a = 0; a < base; a++) {
                        double shift = -k * .5 + (sw ? .125 : .25);
                        add((motif[a] + Vec{i + shift, j + shift, h + shift}) * cell, {});
                    }
        return;
    }
    auto piece = [&](int n, double sign) {
        if (!n)
            return;
        int k = int(std::ceil(std::cbrt(double(n) / base) * .7)) + 1;
        std::vector<Vec> p;
        for (int i = -k; i <= k; i++)
            for (int j = -k; j <= k; j++)
                for (int h = -k; h <= k; h++)
                    for (int a = 0; a < base; a++)
                        p.push_back((motif[a] + Vec{double(i), double(j), double(h)}) * cell);
        auto less = [](Vec a, Vec b) {
            if (length2(a) != length2(b))
                return length2(a) < length2(b);
            if (a.x != b.x)
                return a.x < b.x;
            if (a.y != b.y)
                return a.y < b.y;
            return a.z < b.z;
        };
        std::partial_sort(p.begin(), p.begin() + n, p.end(), less);
        double center = sign == 0 ? 0 : std::max(norm(p[n - 1]) + 1.25 * m.sigma, .245 * config.box);
        for (int i = 0; i < n; ++i) {
            Vec a = p[i];
            if (sign > 0) {
                double t = .49;
                a = {a.x * std::cos(t) - a.y * std::sin(t), a.y * std::cos(t) + a.x * std::sin(t), a.z};
            }
            a.x += sign * center;
            require(extent(a) < config.box * .5, "Sample does not fit box");
            add(a, {});
        }
    };
    if (config.layout == AX_DROPS) {
        require(N >= 2, "Two clusters need at least two sites");
        piece(N / 2, -1);
        piece(N - N / 2, 1);
    } else
        piece(N, 0);
}
World::World(ax_config c) {
    validate(c);
    config = c;
    rng.state = c.seed;
    if (c.layout == AX_CLOUD)
        initCloud();
    else if (c.layout != AX_EMPTY)
        initLattice();
    else
        require(!c.count, "Empty layout must have zero sites");
    thermalize(c.temperature);
    if (c.layout == AX_DROPS) {
        // Incoming drift is initial kinetic energy, not a prescribed animation.
        double speed = std::sqrt(kb * mat().room / mass()) * .95;
        for (u32 i = 0; i < count(); i++)
            v[i].x += (i < count() / 2 ? 1 : -1) * speed;
        Vec drift = mean();
        for (auto &u : v)
            u -= drift;
    }
    force();
}
void World::thermostat(double dt) {
    if (config.tau == 0 || !count())
        return;
    const Vec drift = count() > 1 ? mean() : Vec{};
    const u32 dof = 3 * std::max(1u, count() - 1);
    double K = 0;
    for (auto u : v)
        K += length2(u - drift);
    K *= .5 * mass();
    if (K < 1.e-24) {
        if (!config.temperature)
            return;
        thermalize(config.temperature);
        heat += kinetic() - K;
        for (auto &u : v)
            u += drift;
        return;
    }
    // Stochastic velocity rescaling (Bussi, Donadio, Parrinello, 2007).
    double c = std::exp(-dt / config.tau), a = .5 * (1 - c) * kb * config.temperature;
    double z = std::sqrt(K * c) + std::sqrt(a) * rng.normal();
    double next = z * z + a * chi2(rng, dof - 1);
    double scale = std::copysign(std::sqrt(next / K), z);
    for (auto &u : v)
        u = drift + (u - drift) * scale;
    heat += next - K;
}
void World::bath(double target, double tau) {
    auto c = config;
    c.temperature = target;
    c.tau = tau;
    validate(c);
    config = c;
}
// Resolve the discontinuity of hard-wall impulses separately from the
// continuous molecular force. A kick on the wrong side of an impact can
// otherwise introduce a first-order energy error for an H2 near a wall.
void World::hydrogenBox(double dt) {
    constexpr double eps = 1.e-13;
    const double half = config.box * .5;
    double left = dt;
    unsigned events = 0;
    using Axis = double Vec::*;
    constexpr Axis axes[] = {&Vec::x, &Vec::y, &Vec::z};
    while (left > eps) {
        double h = left, wall = 0;
        Axis axis = nullptr;
        u32 site = 0;
        for (u32 i = 0; i < count(); ++i)
            for (auto a : axes) {
                const double p = x[i].*a, speed = v[i].*a, acc = f[i].*a / mass();
                // The one-sided constraint supplies the reaction at rest.
                if (std::abs(p) == half && p * acc > 0 && std::abs(speed) <= std::abs(acc) * eps) {
                    v[i].*a = 0;
                    continue;
                }
                if (std::abs(p) + std::abs(speed) * h + .5 * std::abs(acc) * h * h < half)
                    continue;
                for (double sign : {-1., 1.}) {
                    const double dist = std::max(0., half - p * sign);
                    const double u = speed * sign, k = acc * sign;
                    if (u <= 0 && k <= 0)
                        continue;
                    double disc = u * u + 2 * k * dist;
                    if (disc <= 0)
                        continue;
                    const double root = std::sqrt(disc);
                    // Positive outgoing root of d = u*t + k*t*t/2.
                    double t = u >= 0 ? 2 * dist / (root + u) : (root - u) / k;
                    if (t <= h) {
                        h = t;
                        axis = a;
                        site = i;
                        wall = sign * half;
                    }
                }
            }
        if (h > eps) {
            const double kick = .5 * h / mass();
            for (u32 i = 0; i < count(); ++i) {
                for (auto a : axes)
                    if (std::abs(x[i].*a) != half || v[i].*a != 0 || (x[i].*a) * (f[i].*a) < 0)
                        v[i].*a += (f[i].*a) * kick;
                x[i] += v[i] * h;
                for (auto a : axes) {
                    if (std::abs(x[i].*a) > half) {
                        x[i].*a = std::copysign(half, x[i].*a);
                    }
                }
            }
            if (axis)
                x[site].*axis = wall;
            force();
            for (u32 i = 0; i < count(); ++i) {
                for (auto a : axes)
                    if (std::abs(x[i].*a) != half || v[i].*a != 0 || (x[i].*a) * (f[i].*a) < 0)
                        v[i].*a += (f[i].*a) * kick;
            }
        }
        if (!axis)
            break;
        require(++events <= 64, "Excessive impacts within a single H step", AX_UNSTABLE);
        v[site].*axis = -std::copysign(std::abs(v[site].*axis), wall);
        left -= h;
    }
    thermostat(dt);
}
void World::tick(double dt) {
    if (config.material == AX_HYDROGEN && config.boundary == AX_WALLS)
        return hydrogenBox(dt);
    const double L = config.box, half = L * .5;
    const double factor = .5 * dt / mass();
    auto reflect = [&](double &p, double &speed) {
        if (p > half) {
            p = L - p;
            speed = -speed;
        } else if (p < -half) {
            p = -L - p;
            speed = -speed;
        }
    };
    auto wrap = [&](double &p) {
        if (p >= half)
            p -= L;
        else if (p < -half)
            p += L;
    };
    for (u32 i = 0; i < count(); i++) {
        Vec &u = v[i], &p = x[i];
        u += f[i] * factor;
        p += u * dt;
        if (config.boundary == AX_PERIODIC) {
            wrap(p.x);
            wrap(p.y);
            wrap(p.z);
        } else {
            reflect(p.x, u.x);
            reflect(p.y, u.y);
            reflect(p.z, u.z);
        }
    }
    force();
    for (u32 i = 0; i < count(); i++)
        v[i] += f[i] * factor;
    thermostat(dt);
}
void World::advance(u32 n) {
    require(n <= 1000000 && steps < UINT64_MAX - n, "Excessive number of steps");
    if (!n)
        return;
    SiteState prior = *this;
    try {
        for (u32 s = 0; s < n; s++) {
            // Keep the nominal clock fixed even when a fast impact requires
            // more than one Verlet substep. Cold samples use one substep.
            const double dt = config.step;
            double remaining = dt;
            unsigned pieces = 0;
            while (remaining > 1.e-12) {
                double limit = .035 * mat().sigma;
                double travel = 0;
                for (u32 i = 0; i < count(); i++) {
                    Vec displacement = (v[i] + f[i] * (.5 * remaining / mass())) * remaining;
                    travel = std::max(travel, length2(displacement));
                }
                require(std::isfinite(travel) && ++pieces <= 64, "Impact exceeds timestep budget",
                        AX_UNSTABLE);
                double h = travel <= limit * limit ? remaining : remaining * limit / std::sqrt(travel);
                tick(h);
                remaining -= h;
            }
            time += dt;
            steps++;
        }
        require(std::isfinite(kinetic() + potential + heat), "Unstable dynamics", AX_UNSTABLE);
    } catch (...) {
        restore(prior);
        throw;
    }
}
} // namespace ax
