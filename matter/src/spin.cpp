#include "sim.hpp"
#include <numeric>
namespace ax {
namespace {
// H2 electronic energies relative to separated atoms, in eV. The same
// FCI/cc-pVQZ samples drive the two-nucleus laboratory.
constexpr double curves[][2] = {
#include "h2.inc"
};
static_assert(std::size(curves) == 501);
struct PairValue {
    double u, d;
};
double slope(int i, int channel) {
    auto u = [&](int k) { return curves[k][channel]; };
    if (i == 0)
        return (-3 * u(i) + 4 * u(i + 1) - u(i + 2)) * 50;
    if (i == 500)
        return (3 * u(i) - 4 * u(i - 1) + u(i - 2)) * 50;
    if (i == 1 || i == 499)
        return (u(i + 1) - u(i - 1)) * 50;
    return (u(i - 2) - 8 * u(i - 1) + 8 * u(i + 1) - u(i + 2)) * (100. / 12.);
}
PairValue interpolate(double r, int channel) {
    if (r >= 5.25)
        return {};
    require(r >= .25, "Hydrogen outside the electronic grid", AX_UNSTABLE);
    double q = (r - .25) * 100;
    int i = std::clamp(int(q), 0, 499);
    double t = q - i;
    double a = curves[i][channel], b = curves[i + 1][channel];
    double m = slope(i, channel) * .01, n = slope(i + 1, channel) * .01;
    double k = 3 * (b - a) - 2 * m - n, l = 2 * (a - b) + m + n;
    double val = a + t * (m + t * (k + t * l)), der = (m + t * (2 * k + 3 * t * l)) * 100;
    // Smooth force at the end of the finite ab initio grid.
    if (r > 4.25) {
        double x = r - 4.25;
        double h = 1 - x * x * x * (10 + x * (6 * x - 15)), dh = -30 * x * x * sq(1 - x);
        der = h * der + val * dh;
        val *= h;
    }
    return {val, der};
}

constexpr u32 maxN = 8, D = 14; // Catalan(4), largest minimal-spin sector
using Matrix = std::array<double, D * D>;
using Column = std::array<double, D>;
struct Spins {
    u32 dim = 0;
    std::array<Matrix, 28> projector{};
    // Construct an orthonormal basis for ker(S-) in the subspace with
    // floor(N/2) up spins. This selects S=0 (even) or S=1/2 (odd).
    explicit Spins(int n) {
        std::vector<int> states;
        std::array<int, 256> index{};
        int up = n / 2;
        for (int mask = 0; mask < (1 << n); ++mask)
            if (std::popcount(unsigned(mask)) == up) {
                index[mask] = int(states.size());
                states.push_back(mask);
            }
        int m = int(states.size());
        using Row = std::vector<double>;
        std::vector<Row> ortho;
        auto append = [&](Row v) {
            for (int pass = 0; pass < 2; pass++)
                for (auto &u : ortho) {
                    double a = std::inner_product(v.begin(), v.end(), u.begin(), 0.);
                    for (int i = 0; i < m; i++)
                        v[i] -= a * u[i];
                }
            double d = std::sqrt(std::inner_product(v.begin(), v.end(), v.begin(), 0.));
            if (d < 1.e-9)
                return;
            for (double &a : v)
                a /= d;
            ortho.push_back(std::move(v));
        };
        for (int mask = 0; mask < (1 << n); mask++)
            if (std::popcount(unsigned(mask)) == up - 1) {
                Row v(m);
                for (int a = 0; a < n; a++)
                    if (!(mask & (1 << a)))
                        v[index[mask | (1 << a)]] = 1;
                append(std::move(v));
            }
        size_t rows = ortho.size();
        for (int a = 0; a < m; a++) {
            Row v(m);
            v[a] = 1;
            append(std::move(v));
        }
        dim = u32(ortho.size() - rows);
        require(ortho.size() == size_t(m) && dim && dim <= D, "Bad spin sector");
        // P_s(ij) = (I - swap(ij))/2. Precompute all pair projectors once.
        u32 k = 0;
        for (int a = 0; a < n; a++)
            for (int b = a + 1; b < n; b++, k++) {
                for (int j = 0; j < m; j++) {
                    int mask = states[j];
                    if (((mask >> a) & 1) == ((mask >> b) & 1))
                        continue;
                    int partner = index[mask ^ (1 << a) ^ (1 << b)];
                    if (partner >= j)
                        continue;
                    for (u32 r = 0; r < dim; r++)
                        for (u32 c = 0; c < dim; c++) {
                            auto &v = ortho[rows + r], &w = ortho[rows + c];
                            projector[k][r * D + c] += .5 * (v[j] - v[partner]) * (w[j] - w[partner]);
                        }
                }
            }
    }
};
const Spins &basis(u32 n) {
    static const std::array<Spins, 9> systems = {Spins(0), Spins(1), Spins(2), Spins(3), Spins(4),
                                                 Spins(5), Spins(6), Spins(7), Spins(8)};
    return systems[n];
}
// A small deterministic Jacobi eigensolver avoids a dependency on BLAS.
// For the ground-state force we need an eigenvector as well as an eigenvalue.
Column ground(Matrix &A, u32 n) {
    Matrix v{};
    for (u32 i = 0; i < n; ++i)
        v[i * D + i] = 1;
    for (int sweep = 0; sweep < 48; ++sweep) {
        bool done = true;
        for (u32 p = 0; p < n; p++)
            for (u32 q = p + 1; q < n; q++) {
                double b = A[p * D + q];
                if (std::abs(b) < 2.e-14)
                    continue;
                done = false;
                double z = (A[q * D + q] - A[p * D + p]) / (2 * b);
                double t = std::copysign(1. / (std::abs(z) + std::sqrt(1 + z * z)), z);
                double c = 1. / std::sqrt(1 + t * t), s = c * t;
                A[p * D + p] -= t * b;
                A[q * D + q] += t * b;
                A[p * D + q] = A[q * D + p] = 0;
                for (u32 k = 0; k < n; k++) {
                    if (k != p && k != q) {
                        double x = A[k * D + p], y = A[k * D + q];
                        A[k * D + p] = A[p * D + k] = c * x - s * y;
                        A[k * D + q] = A[q * D + k] = s * x + c * y;
                    }
                    double x = v[k * D + p], y = v[k * D + q];
                    v[k * D + p] = c * x - s * y;
                    v[k * D + q] = s * x + c * y;
                }
            }
        if (done) {
            u32 lo = 0;
            for (u32 i = 1; i < n; i++)
                if (A[i * D + i] < A[lo * D + lo])
                    lo = i;
            Column psi{};
            for (u32 i = 0; i < n; i++)
                psi[i] = v[i * D + lo];
            return psi;
        }
    }
    throw Fault(AX_UNSTABLE, "Spin Hamiltonian did not converge");
}
} // namespace
void World::hydrogen() {
    require(count() <= maxN, "At most 8 H nuclei", AX_FULL);
    f.assign(count(), {});
    potential = virial = 0;
    stale = true;
    bonds.clear();
    if (count() < 2)
        return;
    const auto &s = basis(count());
    const auto n = s.dim;
    Matrix A{};
    struct Term {
        u32 i, j;
        Vec d;
        double r;
        PairValue sing, trip;
    };
    std::array<Term, 28> terms;
    u32 k = 0;
    for (u32 i = 0; i < count(); i++)
        for (u32 j = i + 1; j < count(); j++) {
            Vec d = delta(x[j] - x[i]);
            double r = norm(d);
            auto sing = interpolate(r, 0), trip = interpolate(r, 1);
            terms[k] = {i, j, d, r, sing, trip};
            for (u32 a = 0; a < n; a++)
                for (u32 b = 0; b < n; b++)
                    A[D * a + b] += (sing.u - trip.u) * s.projector[k][D * a + b];
            k++;
        }
    auto psi = ground(A, n);
    for (u32 l = 0; l < k; l++) {
        auto [i, j, d, r, sing, trip] = terms[l];
        double w = 0;
        for (u32 a = 0; a < n; a++)
            for (u32 b = 0; b < n; b++)
                w += psi[a] * s.projector[l][a * D + b] * psi[b];
        w = std::clamp(w, 0., 1.);
        potential += w * sing.u + (1 - w) * trip.u;
        double der = w * sing.d + (1 - w) * trip.d;
        Vec gradient = d * (der / r);
        f[i] += gradient;
        f[j] -= gradient;
        virial -= r * der;
        bonds.push_back({id[i], id[j], 0, r, w});
    }
    // A molecule is a diagnostic: short, strongly singlet-like and mutual
    // nearest neighbours. The label never enters the Hamiltonian.
    std::array<double, maxN> nearest{};
    nearest.fill(1.12);
    for (u32 l = 0; l < k; l++) {
        auto &t = terms[l];
        nearest[t.i] = std::min(nearest[t.i], t.r);
        nearest[t.j] = std::min(nearest[t.j], t.r);
    }
    std::array<bool, maxN> used{};
    for (u32 l = 0; l < k; l++) {
        auto &t = terms[l];
        if (!used[t.i] && !used[t.j] && t.r <= nearest[t.i] && t.r <= nearest[t.j] &&
            bonds[l].singlet > .75) {
            bonds[l].bound = 1;
            used[t.i] = used[t.j] = true;
        }
    }
}
} // namespace ax
