#include "para.hpp"
#include <numeric>
namespace ax {
namespace {
constexpr double sg[] = {
#include "sg.inc"
};
static_assert(std::size(sg) == 15401);
constexpr double h = 1. / 400, start = 1.5, limit = 40.;
constexpr double lambda = 12.03302473882789; // hbar^2 / (2 m_H2 k_B), K A^2
constexpr int end = 15400;
struct Value {
    double u, du, dd;
};
Value hermite(double a, double da, double b, double db, double x) {
    double l = da * h, m = db * h;
    double k = 3 * (b - a) - 2 * l - m, q = 2 * (a - b) + l + m;
    return {a + x * (l + x * (k + x * q)), (l + x * (2 * k + 3 * x * q)) / h, (2 * k + 6 * x * q) / (h * h)};
}
// Obtain the lowest radial eigenfunction independently of the Monte Carlo
// propagation. March the three-term recurrence from each wall to the well,
// so an exponentially growing numerical solution cannot pollute the tail.
struct Guide {
    std::array<double, end + 1> u{}, du{};
    double energy = dimer(1), decay = std::sqrt(-energy / (2 * lambda));
    Guide() {
        constexpr int join = 780;
        double k = h * h / (2 * lambda);
        auto ratio = [&](int i) { return 2 + k * (sg[i] - energy); };
        u[1] = 1;
        for (int i = 1; i < join; i++)
            u[i + 1] = ratio(i) * u[i] - u[i - 1];
        u[end - 1] = 1;
        for (int i = end - 1; i > join + 1; i--)
            u[i - 1] = ratio(i) * u[i] - u[i + 1];
        double other = ratio(join + 1) * u[join + 1] - u[join + 2];
        for (int i = 1; i < end; i++)
            u[i] = std::log((u[i] / (i <= join ? u[join] : other)) / (start + h * i));
        for (int i = 3; i < end - 2; ++i)
            du[i] = (u[i - 2] - 8 * u[i - 1] + 8 * u[i + 1] - u[i + 2]) / (12 * h);
    }
    Value eval(double r) const {
        constexpr int tail = 11000;
        if (r >= start + tail * h) {
            double a = start + tail * h;
            return {u[tail] - decay * (r - a) - std::log(r / a), -decay - 1 / r, 1 / (r * r)};
        }
        double x = (r - start) * 400;
        int i = int(x);
        return hermite(u[i], du[i], u[i + 1], du[i + 1], x - i);
    }
};
const Guide &guide() {
    static const Guide g;
    return g;
}
} // namespace
double dimer(u32 stride) {
    require(stride == 1 || stride == 2 || stride == 4, "Unsupported radial mesh");
    // Discretize -2 lambda d^2/dr^2 + V for r*psi(r), zero boundary
    // values. A Sturm count brackets the smallest eigenvalue directly.
    const double k = 2 * lambda / sq(stride * h);
    double lo = -33, hi = 0;
    for (int pass = 0; pass < 47; pass++) {
        double e = .5 * (lo + hi), a = 2 * k + sg[stride] - e;
        for (int i = 2 * stride; i < end && a > 0; i += stride)
            a = 2 * k + sg[i] - e - k * k / a;
        if (a <= 0)
            hi = e;
        else
            lo = e;
    }
    return .5 * (lo + hi);
}
double potentialSG(double r) {
    require(between(r, start, limit), "SG range is 1.5..40 Angstrom");
    double x = (r - start) * 400;
    int i = std::min(end - 1, int(x));
    if (i == 0 || i == end - 1)
        return sg[i] + (x - i) * (sg[i + 1] - sg[i]);
    return hermite(sg[i], (sg[i + 1] - sg[i - 1]) / (2 * h), sg[i + 1], (sg[i + 2] - sg[i]) / (2 * h), x - i)
        .u;
}
Projector::Projector(ax_projector c, const World *source) : config(c), rng{c.seed} {
    require(c.molecules >= 2 && c.molecules <= 4 && c.population >= 64 && c.population <= 4096 &&
                between(c.tau, .00005, .0008),
            "Invalid para-H2 projector");
    n = int(c.molecules);
    tau = c.tau;
    if (source) {
        require(source->config.material == AX_HYDROGEN && source->count() == 2 * c.molecules &&
                    source->config.mass == properties(AX_HYDROGEN).mass,
                "Supply a matching light hydrogen sample");
        unsigned count = 0;
        for (const auto &pair : source->bonds)
            if (pair.bound) {
                summary.proton[count++] = pair.first;
                summary.proton[count++] = pair.second;
            }
        require(count == source->count(), "Unpaired atoms in hydrogen sample");
    }
    coeff = n == 4 ? .85 : (n == 3 ? .56 : 0.);
    summary.warmup = std::max(4u, u32(std::ceil(1.2 / (double(AX_PROJECTOR_STEPS) * tau))));
    left = lag = std::max(2u, u32(std::ceil(.5 / (double(AX_PROJECTOR_STEPS) * tau))));
    pop.resize(c.population);
    next.resize(c.population);
    for (auto &w : pop) {
        // No assumed lattice or prescribed orientation.
        Vec sum{};
        for (int i = 0; i < n; ++i) {
            for (;;) {
                Vec p = rng.cube() * 6.0;
                bool ok = true;
                for (int j = 0; j < i; j++)
                    if (norm(w.position[j] - p) < 3.05) {
                        ok = false;
                        break;
                    }
                if (ok) {
                    w.position[i] = p;
                    sum += p;
                    break;
                }
            }
        }
        for (int j = 0; j < n; ++j)
            w.position[j] -= sum * (1. / n);
        require(evaluate(w), "Failed to start projector");
        for (int i = 0; i < 64; ++i)
            propose(w);
    }
    for (int i = 0; i < n; i++)
        summary.example.centre[i] = pop[0].position[i];
}
bool Projector::evaluate(Walker &w) {
    const auto &g = guide();
    w.logWave = w.energy = 0;
    w.drift = {};
    for (int i = 1; i < n; i++)
        for (int j = 0; j < i; j++) {
            Vec d = w.position[i] - w.position[j];
            double r = norm(d);
            if (r < 1.6 || !std::isfinite(r))
                return false;
            auto [u, du, dd] = g.eval(r);
            // Positive, permutation-invariant Jastrow trial function. Soften
            // the long distance envelope for the larger clusters.
            w.logWave += u + coeff * std::log(r);
            du += coeff / r;
            dd -= coeff / (r * r);
            Vec step = d * (du / r);
            w.drift[i] += step;
            w.drift[j] -= step;
            w.energy += (r <= limit ? potentialSG(r) : 0) - 2 * lambda * (dd + 2 * du / r);
        }
    for (int i = 0; i < n; ++i)
        w.energy -= lambda * length2(w.drift[i]);
    return std::isfinite(w.logWave) && std::isfinite(w.energy);
}
bool Projector::propose(Walker &w) {
    Walker y;
    double v = 2 * lambda * tau, s = std::sqrt(v);
    double q = 0;
    Vec sum{};
    for (int i = 0; i < n; i++) {
        Vec eta = rng.thermal();
        y.position[i] = w.position[i] + w.drift[i] * v + eta * s;
        q += length2(eta);
        sum += y.position[i];
    }
    if (!evaluate(y))
        return false;
    for (int i = 0; i < n; i++)
        q -= length2(w.position[i] - y.position[i] - y.drift[i] * v) / v;
    // Metropolized drift-diffusion, then discard the free translation.
    if (std::log(rng.uniform()) > 2 * (y.logWave - w.logWave) + .5 * q)
        return false;
    for (int i = 0; i < n; i++)
        w.position[i] = y.position[i] - sum * (1. / n);
    w.logWave = y.logWave;
    w.energy = y.energy;
    w.drift = y.drift;
    return true;
}
double Projector::resample() {
    // Systematic fixed-population resampling of the short-time weights.
    double weight = 0, e = 0;
    for (auto &w : pop) {
        weight += w.weight;
        e += w.weight * w.energy;
    }
    require(weight > 0 && std::isfinite(e), "Population lost", AX_UNSTABLE);
    double dx = weight / pop.size(), start = rng.uniform() * dx;
    size_t i = 0;
    double sum = pop.front().weight;
    for (size_t j = 0; j < next.size(); ++j) {
        while (sum < start + j * dx && i + 1 < pop.size())
            sum += pop[++i].weight;
        next[j] = pop[i];
        next[j].weight = 1;
    }
    next.swap(pop);
    return e / weight;
}
void Projector::picture() {
    // Descendant weights reduce the bias of the mixed distribution for
    // observables that do not commute with the ground-state Hamiltonian.
    ensemble.resize(pop.size());
    size_t index = 0;
    for (const auto &w : pop) {
        std::copy(w.ancestor.begin(), w.ancestor.end(), ensemble[index++].centre);
        for (int i = 1; i < n; ++i)
            for (int j = 0; j < i; ++j) {
                double r = norm(w.ancestor[i] - w.ancestor[j]);
                ++hist[std::min(int(r * 10), AX_DISTANCE_BINS - 1)];
                radial += r;
                ++pairs;
            }
    }
    auto &source = pop[(summary.blocks * 337u) % pop.size()].ancestor;
    for (int i = 0; i < n; i++)
        summary.example.centre[i] = source[i];
    summary.snapshots += u32(pop.size());
    summary.mean_distance = radial / double(pairs);
}
void Projector::block() {
    if (left == lag)
        for (auto &w : pop)
            w.ancestor = w.position;
    int accepted = 0;
    double sum = 0;
    constexpr int stride = 8;
    for (int k = 0; k < AX_PROJECTOR_STEPS / stride; k++) {
        for (auto &w : pop) {
            double integral = 0;
            for (int j = 0; j < stride; j++) {
                double e = w.energy;
                accepted += propose(w);
                integral += .5 * (e + w.energy);
            }
            w.weight = std::exp(-tau * integral);
        }
        sum += resample();
    }
    summary.accepted = double(accepted) / (AX_PROJECTOR_STEPS * pop.size());
    summary.block_K = sum / (AX_PROJECTOR_STEPS / stride);
    ++summary.blocks;
    if (summary.blocks <= summary.warmup) {
        for (int i = 0; i < n; i++)
            summary.example.centre[i] = pop[0].position[i];
        return;
    }
    if (!--left) {
        picture();
        left = lag;
    }
    double diff = summary.block_K - summary.mean_K;
    auto b = ++summary.measured;
    summary.mean_K += diff / b;
    m2 += diff * (summary.block_K - summary.mean_K);
    if (b >= 2)
        summary.sem_K = std::sqrt(std::max(0., m2) / (b * double(b - 1)));
}
void Projector::run(u32 blocks) {
    require(blocks <= 1024 && summary.blocks + blocks <= 100000, "Excessive number of blocks");
    while (blocks--)
        block();
}
void Projector::poses(ax_pose *out, u32 capacity) const {
    require(out, "Null pose buffer");
    require(capacity >= ensemble.size(), "Short pose buffer", AX_FULL);
    require(!ensemble.empty(), "No projected samples yet", AX_IDLE);
    std::copy(ensemble.begin(), ensemble.end(), out);
}
void Projector::distances(double *out, u32 capacity) const {
    require(out, "Null histogram");
    require(capacity >= AX_DISTANCE_BINS, "Short histogram", AX_FULL);
    for (size_t i = 0; i < hist.size(); ++i)
        out[i] = pairs ? hist[i] / double(pairs) : 0;
}
} // namespace ax
