#include "motion.hpp"
#include <numeric>
namespace ax {
namespace {
constexpr double lambda = 12.03302473882789;
constexpr double table[] = {
#include "sg.inc"
};
constexpr double rmin = 1.5;
// Cubic interpolation of the native Silvera-Goldman grid. The hot path
// visits the periodic images, including those outside the nearest cube.
template <bool gradient> double value(double r2, double &dOverR) {
    if (r2 <= rmin * rmin)
        return 1.e13;
    double r = std::sqrt(r2), x = (r - rmin) * 400.;
    int j = int(x);
    double y = x - j;
    double a = table[j], b = table[j + 1];
    double m = j == 0 ? b - a : .5 * (b - table[j - 1]), n = .5 * (table[j + 2] - a);
    double k = 3 * (b - a) - 2 * m - n, q = 2 * (a - b) + m + n;
    if constexpr (gradient)
        dOverR = 400 * (m + y * (2 * k + 3 * y * q)) / r;
    return a + y * (m + y * (k + y * q));
}
template <bool force> double sumImages(Vec nearest, double L, double shift, Vec *gradient, double *virial) {
    const double rc2 = L * L;
    double v = 0;
    double nearX = nearest.x, nearY = nearest.y, nearZ = nearest.z;
    double farX = nearX - std::copysign(L, nearX);
    double farY = nearY - std::copysign(L, nearY);
    double farZ = nearZ - std::copysign(L, nearZ);
    for (double x : {nearX, farX})
        for (double y : {nearY, farY}) {
            double rxy = x * x + y * y;
            if (rxy >= rc2)
                continue;
            for (double z : {nearZ, farZ}) {
                double r2 = rxy + z * z;
                if (r2 >= rc2)
                    continue;
                double m = 0;
                v += value<force>(r2, m) - shift;
                if constexpr (force) {
                    *gradient += Vec{x, y, z} * m;
                    *virial += m * r2;
                }
            }
        }
    return v;
}
} // namespace
Vec Cryo::image(Vec a) const {
    auto wrap = [this](double v) { return v - L * std::nearbyint(v / L); };
    return {wrap(a.x), wrap(a.y), wrap(a.z)};
}
Vec Cryo::centre(int i) const {
    Vec sum{};
    for (auto &u : x)
        sum += u[i];
    return sum * (1. / P);
}
double Cryo::pair(Vec d, Vec *gradient, double *virial) const {
    if (!gradient)
        return sumImages<false>(image(d), L, shift, nullptr, nullptr);
    *gradient = {};
    *virial = 0;
    return sumImages<true>(image(d), L, shift, gradient, virial);
}
void Cryo::setDensity(double density) {
    require(between(density, .018, .034), "Invalid para-H2 density");
    rho = density;
    L = std::cbrt(N / rho);
    shift = potentialSG(L);
    tail = sgTail(L, shift, density);
}
double sgPair(Vec nearest, double box, double shift, Vec &gradient) {
    double v = 0;
    gradient = {};
    return sumImages<true>(nearest, box, shift, &gradient, &v);
}
double sgTail(double L, double shift, double rho) {
    // Mean-field outside one box length. Account for the energy shift
    // inside rc too. The residual beyond 40 A uses the leading C6 term.
    const int intervals = 4096;
    double width = (40. - L) / intervals;
    double tail = L * L * L * shift / 3.;
    for (int k = 0; k < intervals; ++k) {
        double r = L + (k + .5) * width;
        tail += width * r * r * potentialSG(r);
    }
    tail -= 315775.0248 * 12.14 * std::pow(.529177210544, 6) / (3 * 40. * 40 * 40);
    tail *= 2 * pi * rho;
    return tail;
}
Cryo::Cryo(ax_cryo_config c, const ax_motion_frame *carried)
    : rng{c.seed}, seed(c.seed), lattice(c.fcc), P(int(c.beads)) {
    require(c.fcc <= 1 && std::has_single_bit(c.beads) && (P == 1 || P >= 8) && P <= AX_MAX_BEADS,
            "Invalid para-H2 layout or bead count");
    bath(c.temperature);
    setDensity(c.density);
    x.resize(P);
    cache.resize(P);
    next.resize(P);
    constexpr Vec motif[] = {{0, 0, 0}, {.5, .5, 0}, {.5, 0, .5}, {0, .5, .5}};
    for (int i = 0; i < N; ++i) {
        if (carried) {
            require(!c.fcc && std::abs(carried->box - L) < 1.e-10, "Incompatible box for quantum projection");
            x[0][i] = carried->position[i];
            for (int j = 2 * i; j < 2 * i + 2; ++j) {
                proton[j] = carried->proton[j];
                electron[j] = carried->electron[j];
            }
        } else if (c.fcc) {
            const int j = i / 4;
            x[0][i] = (motif[i % 4] + Vec{(j & 1) - .75, ((j >> 1) & 1) - .75, (j >> 2) - .75}) * (L * .5);
        } else {
            for (int trial = 0;; ++trial) {
                require(trial < 100000, "Failed to prepare disordered bulk phase");
                Vec p = rng.cube() * L;
                bool ok = true;
                for (int j = 0; j < i; ++j)
                    if (length2(image(p - x[0][j])) < sq(2.40)) {
                        ok = false;
                        break;
                    }
                if (ok) {
                    x[0][i] = p;
                    break;
                }
            }
        }
        for (int j = 0; j < i; j++)
            cache[0][i][j] = cache[0][j][i] = pair(x[0][i] - x[0][j]);
    }
    for (int k = 1; k < P; ++k) {
        cache[k] = cache[0];
        x[k] = x[0];
    }
}
std::array<u32, 8> hydrogenSources(const World &w, const ax_plasma *gas) {
    require(w.count() == 8 && w.config.material == AX_HYDROGEN &&
                w.config.mass == properties(AX_HYDROGEN).mass,
            "H2 sample must contain 8 light H nuclei");
    if (gas) {
        inventory(*gas);
        require(gas->atoms == 8, "Incomplete gas inventory");
    }
    std::array<u32, 8> ids{};
    std::array<bool, 9> seen{};
    size_t i = 0;
    for (const auto &bond : w.bonds)
        if (bond.bound) {
            for (auto id : {bond.first, bond.second}) {
                require(id >= 1 && id <= 8 && !seen[id] && i < ids.size(), "Invalid hydrogen source IDs");
                ids[i++] = id;
                seen[id] = true;
            }
        }
    require(i == ids.size(), "Each source cell must contain 4 bound H2 molecules");
    return ids;
}
void Cryo::supply(int cell, const World &w, const ax_plasma *gas) {
    require(cell >= 0 && cell < AX_CELLS, "Invalid cell index");
    int i = 8 * cell;
    for (auto id : hydrogenSources(w, gas)) {
        proton[i] = 8 * cell + id;
        electron[i] = gas ? 8 * cell + gas->occupant[id - 1] : 0;
        ++i;
    }
}
void Cryo::bath(double temperature) {
    require(between(temperature, 3., 80.), "Use 3 to 80 K");
    T = temperature;
    sweeps = moves = accepted = bridges = rebuilt = 0;
}
bool Cryo::attempt(int id, int first, int length) {
    double delta = 0;
    for (int k = 0; k < length; k++) {
        int b = (first + k) & (P - 1);
        for (int j = 0; j < N; ++j)
            if (j != id) {
                double v = pair(proposed[k] - x[b][j]);
                if (v > 1.e10)
                    return false;
                next[k][j] = v;
                delta += v - cache[b][id][j];
            }
    }
    if (delta > 0 && -P * T * std::log(rng.uniform()) <= delta)
        return false;
    for (int k = 0; k < length; k++) {
        int b = (first + k) & (P - 1);
        x[b][id] = proposed[k];
        for (int j = 0; j < N; ++j)
            if (j != id)
                cache[b][id][j] = cache[b][j][id] = next[k][j];
    }
    return true;
}
void Cryo::sweep() {
    // A rigid translation changes the centroid but not the free action.
    // Endpoints are held fixed in each free Brownian bridge. Its proposal
    // ratio cancels the kinetic part of the primitive path action exactly.
    const double amplitude = .153 * std::sqrt(T);
    int segment = 2;
    while (segment < P && segment / (T * P) < .017)
        segment *= 2;
    for (int i = 0; i < N; ++i) {
        Vec move = rng.cube() * amplitude;
        for (int b = 0; b < P; b++)
            proposed[b] = x[b][i] + move;
        ++moves;
        if (attempt(i, 0, P))
            ++accepted;
        if (P > 1) {
            int span = segment > 2 && rng.uniform() < .32 ? segment / 2 : segment;
            int offset = int(rng.uniform() * P);
            for (int j = 0; j < P; j += span) {
                int first = (offset + j) & (P - 1);
                Vec p = x[first][i], end = x[(first + span) & (P - 1)][i];
                for (int l = 1; l < span; ++l) {
                    double inv = 1. / (span - l + 1);
                    p += (end - p) * inv + rng.thermal() * std::sqrt(2 * lambda * (1 - inv) / (P * T));
                    proposed[l - 1] = p;
                }
                ++bridges;
                if (attempt(i, first + 1, span - 1))
                    ++rebuilt;
            }
        }
        // Keep each polymer unwrapped, translating only by whole boxes.
        Vec c = centre(i), offset = image(c) - c;
        if (length2(offset) > 0)
            for (int b = 0; b < P; ++b) {
                x[b][i] += offset;
                for (int j = 0; j < N; ++j)
                    if (j != i)
                        cache[b][i][j] = cache[b][j][i] = pair(x[b][i] - x[b][j]);
            }
    }
    ++sweeps;
}
void Cryo::refine() {
    require(P >= 8 && P < AX_MAX_BEADS, "Select an 8 to 128 bead path to refine");
    auto paths = x;
    auto energies = cache;
    Random gen = rng;
    paths.resize(2 * P);
    energies.resize(2 * P);
    std::vector<Values> temp(2 * P);
    for (int b = 0; b < P; ++b) {
        paths[2 * b] = x[b];
        energies[2 * b] = cache[b];
        for (int i = 0; i < N; ++i) {
            Vec mid = (x[b][i] + x[(b + 1) % P][i]) * .5;
            for (int draw = 0;; draw++) {
                require(draw < 1024, "Unable to refine this path", AX_UNSTABLE);
                Vec p = mid + gen.thermal() * std::sqrt(.5 * lambda / (T * P));
                bool valid = true;
                for (int j = 0; j < i; ++j) {
                    Vec d = p - paths[2 * b + 1][j];
                    if (length2(image(d)) < sq(1.65)) {
                        valid = false;
                        break;
                    }
                    energies[2 * b + 1][i][j] = energies[2 * b + 1][j][i] = pair(d);
                }
                if (valid) {
                    paths[2 * b + 1][i] = p;
                    break;
                }
            }
        }
    }
    P *= 2;
    rng = gen;
    x.swap(paths);
    cache.swap(energies);
    next.swap(temp);
    bath(T);
}
void Cryo::reseed(u64 stream) {
    seed = stream;
    rng = Random{stream};
    bath(T);
}
double Cryo::logVolumeRatio(Cryo &trial, double nextDensity, double MPa) const {
    // Scale a ring's centroid, retaining its Cartesian fluctuations.
    // The free action is unchanged. The integration measure in log(V) is
    // V^(N+1): N centre coordinates plus dV = V dlog(V), independent of P.
    require(&trial != this && trial.P == P && trial.T == T, "Inconsistent volume workspace");
    trial.setDensity(nextDensity);
    std::array<Vec, N> displacement;
    for (int i = 0; i < N; ++i)
        displacement[i] = centre(i) * (trial.L / L - 1.);
    double delta = 0;
    for (int b = 0; b < P; ++b) {
        auto &points = trial.x[b];
        for (int i = 0; i < N; ++i) {
            points[i] = x[b][i] + displacement[i];
            for (int j = 0; j < i; ++j) {
                double v = trial.pair(points[i] - points[j]);
                if (v > 1.e10)
                    return -std::numeric_limits<double>::infinity();
                trial.cache[b][i][j] = trial.cache[b][j][i] = v;
                delta += v - cache[b][i][j];
            }
        }
    }
    const double dV = N / nextDensity - N / rho;
    const double dU = delta / P + N * (trial.tail - tail);
    return (N + 1) * std::log(rho / nextDensity) - (dU + MPa * dV / 13.80649) / T;
}
ax_volume_stats Cryo::isobaric(u32 n, double MPa, double width) {
    require(n > 0 && n <= 100000 && between(MPa, 0., 200.) && between(width, .0001, .2),
            "Invalid pressure trial");
    Cryo trial(*this);
    ax_volume_stats stats{};
    for (u32 k = 1; k <= n; ++k) {
        sweep();
        double density = rho * std::exp((2 * rng.uniform() - 1) * width);
        if (!between(density, .018, .034))
            ++stats.limited;
        else {
            const double logRatio = logVolumeRatio(trial, density, MPa);
            if (logRatio >= 0 || std::log(rng.uniform()) < logRatio) {
                x.swap(trial.x);
                cache.swap(trial.cache);
                L = trial.L;
                shift = trial.shift;
                tail = trial.tail;
                rho = trial.rho;
                ++stats.accepted;
            }
        }
        double volume = N / rho;
        double d = volume - stats.mean_volume_A3;
        stats.mean_volume_A3 += d / k;
        stats.variance_volume_A6 += d * (volume - stats.mean_volume_A3);
    }
    stats.variance_volume_A6 /= n;
    return stats;
}
void Cryo::run(u32 n) {
    require(n <= 100000, "Too many sweeps per call");
    while (n--)
        sweep();
}
void Cryo::read(Vec *out, u32 capacity) const {
    require(out, "Missing path output");
    require(capacity >= unsigned(N * P), "Insufficient paths buffer", AX_FULL);
    for (int i = 0; i < N; ++i)
        for (int b = 0; b < P; ++b)
            *out++ = x[b][i];
}
void Cryo::scatter(const Vec *wave, double *out, u32 n) const {
    require(wave && out && n > 0 && n <= 65536, "Invalid diffraction grid");
    for (u32 j = 0; j < n; ++j)
        require(finite(wave[j]) && extent(wave[j]) <= 5000, "Invalid scattering vector");
    std::vector<Vec> sites;
    sites.reserve(N * P);
    for (const auto &slice : x)
        for (auto site : slice)
            sites.push_back(image(site) * (2 * pi / L));
    for (u32 j = 0; j < n; ++j) {
        double intensity = 0;
        for (int b = 0; b < P; ++b) {
            double re = 0, im = 0;
            for (int i = 0; i < N; ++i) {
                const auto angle = dot(wave[j], sites[b * N + i]);
                re += std::cos(angle);
                im += std::sin(angle);
            }
            intensity += re * re + im * im;
        }
        out[j] = intensity / (double(P) * N * N);
    }
}
ax_sample Cryo::sample() const {
    ax_sample s{};
    s.sweeps = sweeps;
    s.beads = P;
    s.traced = proton.front() != 0;
    s.box = L;
    s.temperature = T;
    s.moves = moves ? double(accepted) / moves : 0;
    s.bridges = bridges ? double(rebuilt) / bridges : 0;
    std::copy(proton.begin(), proton.end(), s.proton);
    std::copy(electron.begin(), electron.end(), s.electron);
    for (int i = 0; i < N; ++i) {
        s.centroid[i] = centre(i);
        s.bead[i] = image(x[0][i]);
        for (int b = 0; b < P; ++b) {
            s.radius_A += length2(x[b][i] - s.centroid[i]);
            s.thermo_K += length2(x[b][i] - x[(b + 1) & (P - 1)][i]);
        }
    }
    s.q6 = centroidQ6(s.centroid, L);
    s.radius_A = std::sqrt(s.radius_A / (P * N));
    s.thermo_K = 1.5 * P * T - s.thermo_K * (T * T * P / (4 * lambda * N));
    const double bin = L / (2 * AX_CRYO_BINS);
    for (int b = 0; b < P; ++b) {
        auto &r = x[b];
        for (int i = 0; i < N; i++)
            for (int j = 0; j < i; j++) {
                Vec d = r[i] - r[j], gradient;
                double v;
                s.potential_K += pair(d, &gradient, &v);
                s.kinetic_K += dot(gradient, d - (s.centroid[i] - s.centroid[j]));
                s.pressure_MPa += v;
                int k = int(norm(image(d)) / bin);
                if (k < AX_CRYO_BINS)
                    s.rdf[k] += 2;
            }
        // Mean of four independent {111} Bragg intensities, one sample
        // per imaginary-time slice. Perfect two-cell FCC has value 1.
        for (int sy : {-1, 1})
            for (int sz : {-1, 1}) {
                double c = 0, q = 0;
                for (Vec p : r) {
                    double k = (4 * pi / L) * (p.x + sy * p.y + sz * p.z);
                    c += std::cos(k);
                    q += std::sin(k);
                }
                s.bragg += (c * c + q * q) / (4. * P * N * N);
            }
    }
    for (int k = 0; k < AX_CRYO_BINS; ++k)
        s.rdf[k] /= P * N * rho * (4 * pi / 3) * bin * bin * bin * (1 + 3 * k + 3 * k * k);
    s.potential_K = s.potential_K / (N * P) + tail;
    s.kinetic_K = 1.5 * T + s.kinetic_K / (2 * N * P);
    s.pressure_MPa = (2 * s.kinetic_K / 3 - s.pressure_MPa / (3 * N * P) + tail) * rho * 13.80649;
    return s;
}
} // namespace ax
