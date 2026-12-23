#include "field.h"
#include <numbers>
namespace chem {
namespace {
struct Primitive {
    double exponent, coeff;
};
struct Contraction {
    int method, number, l, count;
    Primitive terms[7];
};
constexpr Contraction contractions[] = {
#include "../../vendor/tblite/basis.inc"
};
struct Function {
    const Contraction *shell;
    V center;
    int axis;
};
std::vector<Function> functions(const Atoms &a, int model) {
    std::vector<Function> basis;
    // Spherical p-shell ordering in tblite Integral/Trafo is (y,z,x).
    for (auto &atom : a)
        for (auto &g : contractions)
            if (g.method == model && g.number == atom.z()) {
                for (int i = 0; i < 2 * g.l + 1; i++)
                    basis.push_back({&g, atom.r / bohr, g.l ? (i + 1) % 3 : -1});
            }
    return basis;
}
double overlap(const Function &u, const Function &v) {
    double value = 0;
    for (int i = 0; i < u.shell->count; i++)
        for (int j = 0; j < v.shell->count; j++) {
            auto [a, ca] = u.shell->terms[i];
            auto [b, cb] = v.shell->terms[j];
            double p = a + b;
            V d = u.center - v.center;
            V product = (u.center * a + v.center * b) / p;
            double factor = 1;
            if (u.axis >= 0)
                factor *= (product - u.center)[u.axis];
            if (v.axis >= 0)
                factor *= (product - v.center)[v.axis];
            if (u.axis >= 0 && u.axis == v.axis)
                factor += .5 / p;
            value +=
                ca * cb * factor * std::pow(std::numbers::pi / p, 1.5) * std::exp(-a * b / p * d.dot(d));
        }
    return value;
}
} // namespace
std::vector<double> overlaps(const Atoms &a, int model) {
    auto f = functions(a, model);
    std::vector<double> s;
    for (const auto &u : f)
        for (const auto &v : f)
            s.push_back(overlap(u, v));
    return s;
}
double pointValue(const Atoms &a, const Result &r, int model, int orbital, V x) {
    std::vector<double> chi;
    for (auto &f : functions(a, model)) {
        V d = x / bohr - f.center;
        double radial = 0;
        for (int i = 0; i < f.shell->count; ++i) {
            auto [alpha, c] = f.shell->terms[i];
            radial += c * std::exp(-alpha * d.dot(d));
        }
        chi.push_back(f.axis < 0 ? radial : radial * d[f.axis]);
    }
    double result = 0;
    int n = chi.size();
    for (int i = 0; i < n; ++i) {
        if (orbital >= 0)
            result += r.coeff.at(orbital * n + i) * chi[i];
        else
            for (int j = 0; j < n; ++j)
                result += r.P.at(i * n + j) * chi[i] * chi[j];
    }
    return result;
}
std::vector<float> fieldData(const Atoms &a, const Result &r, int model, int orbital) {
    if (a.empty() || orbital >= int(r.levels.size()))
        throw std::runtime_error("Нет такой орбитали");
    V lo = a[0].r, hi = lo;
    int n = 0, count = 0;
    // Floats 0..15 are reserved for the affine camera-to-texture map.
    // The rest is invariant during camera motion and keys the GPU cache.
    std::vector<float> data(32);
    for (auto &atom : a) {
        for (int k = 0; k < 3; ++k) {
            lo[k] = std::min(lo[k], atom.r[k]);
            hi[k] = std::max(hi[k], atom.r[k]);
        }
        for (auto &g : contractions)
            if (g.method == model && g.number == atom.z()) {
                for (double x : atom.r.data)
                    data.push_back(x / bohr);
                data.push_back(g.l);
                for (auto &p : g.terms) {
                    data.push_back(p.exponent);
                    data.push_back(p.coeff);
                }
                data.push_back(g.count);
                data.push_back(0);
                n += g.l * 2 + 1;
                count++;
            }
    }
    if (n != int(r.levels.size()) || n > 128 || int(data.size()) != 32 + 20 * count)
        throw std::runtime_error("Несовпадение размера базиса");
    for (int i = 0; i < 3; ++i) {
        data[16 + i] = (lo[i] - 2.25) / bohr;
        data[20 + i] = (hi[i] - lo[i] + 4.5) / bohr;
    }
    data[19] = count;
    data[23] = n;
    data[24] = orbital < 0 ? 0 : 1;
    data[25] = data.size();
    if (orbital < 0)
        data.insert(data.end(), r.P.begin(), r.P.end());
    else
        data.insert(data.end(), r.coeff.begin() + n * orbital, r.coeff.begin() + n * (orbital + 1));
    return data;
}
} // namespace chem
