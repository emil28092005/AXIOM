#include "modes.h"
#include <numeric>
#include <numbers>

namespace chem {
namespace {
using R = std::vector<double>;
double dot(const R &a, const R &b) {
    return std::inner_product(a.begin(), a.end(), b.begin(), 0.);
}
constexpr double speedOfLight = 2.99792458e10; // cm/s
// Cyclic Jacobi rotations of a small, real symmetric matrix.
// Columns of vectors form the orthogonal eigenbasis.
void eigensystem(R &a, R &vectors, int n) {
    vectors.assign(n * n, 0);
    for (int i = 0; i < n; i++)
        vectors[i * n + i] = 1;
    for (int sweep = 0; sweep < 90; ++sweep) {
        bool done = true;
        for (int p = 0; p < n; ++p)
            for (int q = p + 1; q < n; ++q) {
                double off = a[p * n + q], pp = a[p * n + p], qq = a[q * n + q];
                if (std::abs(off) < 1e-13 * (1. + std::abs(pp) + std::abs(qq)))
                    continue;
                done = false;
                double tau = .5 * (qq - pp) / off;
                double t = std::copysign(1., tau) / (std::abs(tau) + std::hypot(1., tau));
                double c = 1. / std::sqrt(1. + t * t), s = t * c;
                for (int i = 0; i < n; i++) {
                    double vp = vectors[i * n + p], vq = vectors[i * n + q];
                    vectors[i * n + p] = c * vp - s * vq;
                    vectors[i * n + q] = s * vp + c * vq;
                    if (i == p || i == q)
                        continue;
                    double x = a[i * n + p], y = a[i * n + q];
                    a[p * n + i] = a[i * n + p] = c * x - s * y;
                    a[q * n + i] = a[i * n + q] = s * x + c * y;
                }
                a[p * n + p] = pp - t * off;
                a[q * n + q] = qq + t * off;
                a[p * n + q] = a[q * n + p] = 0;
            }
        if (done)
            return;
    }
    throw std::runtime_error("Матрица колебаний не сошлась");
}
} // namespace
double Mode::peak() const {
    double scale = 0;
    for (auto &v : displacement)
        scale = std::max(scale, v.norm());
    return scale;
}
double Mode::period() const {
    return frequency > 0 ? 1e15 / (frequency * speedOfLight) : 0;
}
bool Harmonics::matches(const Atoms &a, int level) const {
    if (model != level || reference.size() != a.size())
        return false;
    for (size_t i = 0; i < a.size(); i++)
        if (a[i].z() != reference[i].z() || a[i].r != reference[i].r || a[i].fixed)
            return false;
    return true;
}
void Harmonics::begin(const Atoms &a, int level, double dx) {
    validate(a);
    if (a.size() < 2)
        throw std::runtime_error("Нужно хотя бы два атома");
    for (auto &x : a)
        if (x.fixed)
            throw std::runtime_error("Для свободных колебаний открепи все атомы");
    if (!(dx >= .0002 && dx <= .02))
        throw std::runtime_error("Некорректное смещение");
    model = level;
    reference = a;
    column = 0;
    spacing = dx;
    asymmetry = 0;
    modes.clear();
    int n = a.size() * 3;
    hessian.assign(n * n, 0);
    dipoleGradient.assign(n, {});
}
bool Harmonics::nextColumn() {
    int n = int(reference.size()) * 3;
    if (column == n)
        return false;
    auto b = reference;
    b[column / 3].r[column % 3] += spacing;
    auto plus = evaluate(b, model);
    b = reference;
    b[column / 3].r[column % 3] -= spacing;
    auto minus = evaluate(b, model);
    for (int j = 0; j < n; j++) {
        hessian[n * j + column] = (minus.forces[j / 3][j % 3] - plus.forces[j / 3][j % 3]) / (2 * spacing);
    }
    dipoleGradient[column] = (plus.dipole - minus.dipole) / (2 * spacing);
    if (++column == n) {
        for (int j = 0; j < n; ++j)
            for (int k = 0; k < j; ++k) {
                double &x = hessian[j * n + k], &y = hessian[k * n + j];
                asymmetry = std::max(asymmetry, std::abs(x - y));
                x = y = (x + y) * .5;
            }
        diagonalize(reference);
    }
    return true;
}
void Harmonics::diagonalize(const Atoms &a) {
    int n = 3 * a.size();
    if (column != n || !matches(a, model))
        throw std::runtime_error("Изменилась геометрия");
    modes.clear();
    R sqrtMass(n);
    double mass = 0;
    V center;
    for (int i = 0; i < n / 3; i++) {
        mass += a[i].mass();
        center = center + a[i].r * a[i].mass();
        for (int j = 0; j < 3; ++j)
            sqrtMass[3 * i + j] = std::sqrt(a[i].mass());
    }
    center = center / mass;
    // Build orthogonal complements of translations and rotations with
    // reorthogonalization. Linear geometries contribute five rigid vectors.
    std::vector<R> basis;
    auto orthogonalize = [&](R v, double eps) {
        for (int rep = 0; rep < 2; rep++)
            for (auto &u : basis) {
                double p = dot(u, v);
                for (int i = 0; i < n; i++)
                    v[i] -= p * u[i];
            }
        double norm = std::sqrt(dot(v, v));
        if (norm < eps)
            return;
        for (double &x : v)
            x /= norm;
        basis.push_back(std::move(v));
    };
    for (int k = 0; k < 6; k++) {
        V unit;
        unit[k % 3] = 1;
        R rigid(n);
        for (int i = 0; i < n / 3; i++) {
            V v = k < 3 ? unit : unit.cross(a[i].r - center);
            for (int j = 0; j < 3; j++)
                rigid[3 * i + j] = v[j] * sqrtMass[3 * i];
        }
        orthogonalize(rigid, 1e-7 * std::sqrt(mass));
    }
    rigidRank = basis.size();
    for (int i = 0; i < n && int(basis.size()) < n; i++) {
        R v(n);
        v[i] = 1;
        orthogonalize(v, 1.e-9);
    }
    if (int(basis.size()) != n)
        throw std::runtime_error("Не удалось выделить внутренние моды");
    int m = n - rigidRank;
    R reduced(m * m);
    for (int i = 0; i < m; i++) {
        R v(n);
        for (int j = 0; j < n; ++j)
            for (int k = 0; k < n; ++k)
                v[j] += hessian[j * n + k] * basis[rigidRank + i][k] / (sqrtMass[j] * sqrtMass[k]);
        for (int j = 0; j <= i; j++)
            reduced[i * m + j] = reduced[j * m + i] = dot(v, basis[rigidRank + j]);
    }
    R vectors;
    eigensystem(reduced, vectors, m);
    for (int i = 0; i < m; ++i) {
        Mode mode;
        double lambda = reduced[i * m + i];
        double omega = std::sqrt(std::abs(lambda) / amu);
        mode.frequency = std::copysign(omega * 1e15 / (2 * std::numbers::pi * speedOfLight), lambda);
        mode.displacement.resize(a.size());
        V dip;
        for (int j = 0; j < n; j++) {
            double q = 0;
            for (int k = 0; k < m; ++k)
                q += basis[rigidRank + k][j] * vectors[k * m + i];
            q /= sqrtMass[j];
            mode.displacement[j / 3][j % 3] = q;
            dip = dip + dipoleGradient[j] * q;
        }
        mode.intensity = dip.dot(dip);
        modes.push_back(std::move(mode));
    }
    std::sort(modes.begin(), modes.end(),
              [](const auto &a, const auto &b) { return a.frequency < b.frequency; });
}
// NIST Chemistry WebBook gas-phase fundamentals. Only assign the three
// modes of an ordinary, symmetric bent water isotopologue.
int waterKind(const Atoms &a) {
    if (a.size() != 3)
        return -1;
    int o = -1;
    int h = -1;
    for (int i = 0; i < 3; i++) {
        if (a[i].type == 4 && o == -1)
            o = i;
        else if (a[i].z() == 1 && (h == -1 || a[i].type == h))
            h = a[i].type;
        else
            return -1;
    }
    if (o < 0)
        return -1;
    auto u = a[(o + 1) % 3].r - a[o].r, v = a[(o + 2) % 3].r - a[o].r;
    if (std::abs(u.norm() - v.norm()) > .02 || u.norm() > 1.15 || std::abs(u.unit().dot(v.unit())) > .75)
        return -1;
    return h;
}
int waterMode(const Atoms &a, const Mode &m) {
    if (waterKind(a) < 0)
        return -1;
    int o = a[0].z() == 8 ? 0 : a[1].z() == 8 ? 1 : 2;
    auto radial = [&](int j) {
        return (m.displacement[j] - m.displacement[o]).dot((a[j].r - a[o].r).unit());
    };
    auto x = radial((o + 1) % 3), y = radial((o + 2) % 3);
    if (x * x + y * y < .4 * m.peak() * m.peak())
        return 0;
    return x * y > 0 ? 1 : 2;
}
double waterReference(int kind, int mode) {
    static constexpr double values[][3] = {{1594.59, 3656.65, 3755.79}, {1178.33, 2671.46, 2788.05}};
    return kind < 0 || kind > 1 || mode < 0 || mode > 2 ? 0 : values[kind][mode];
}
} // namespace chem
