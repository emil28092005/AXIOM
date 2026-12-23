#include "transfer.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
namespace matter {
namespace {
using chem::Atom;
using chem::V;
V xyz(ax_vec v) {
    return {v.x, v.y, v.z};
}
ax_vec xyz(V v) {
    return {v[0], v[1], v[2]};
}
void ensure(bool ok, const char *reason) {
    if (!ok)
        throw std::runtime_error(reason);
}
std::array<int, 3> composition(double mass) {
    for (int o : {4, 8})
        for (int a : {0, 1})
            for (int b : {0, 1}) {
                double m = chem::elements[o].mass + chem::elements[a].mass + chem::elements[b].mass;
                if (std::abs(m - mass) < 1.e-6)
                    return {o, a, b};
            }
    throw std::runtime_error("Не удалось однозначно восстановить изотопы по массе частицы.");
}
double validate(const chem::Atoms &atoms, const chem::Result &r, int o, int a, int b) {
    ensure(atoms[o].z() == 8 && atoms[a].z() == 1 && atoms[b].z() == 1,
           "Нужна молекула с одним O и двумя H.");
    double mass = atoms[o].mass();
    for (int h : {a, b}) {
        double d = (atoms[h].r - atoms[o].r).norm();
        ensure(d >= .62 && d <= 1.28 && r.order(o, h) > .32,
               "Нужны две целые связи O–H. Для сборки попробуйте «Минимум».");
        mass += atoms[h].mass();
    }
    return mass;
}
} // namespace
double waterMass(const chem::Atoms &a, const chem::Result &r) {
    ensure(a.size() == 3, "Для этого перехода выберите одну молекулу H₂O.");
    int o = 0;
    while (o < 3 && a[o].z() != 8)
        ++o;
    ensure(o < 3, "Нужна молекула H₂O.");
    return validate(a, r, o, (o + 1) % 3, (o + 2) % 3);
}
Cluster Cluster::expand(const Snapshot &s, int index, int neighbors) {
    ensure(s.c.material == AX_WATER && index >= 0 && size_t(index) < s.bodies.size(),
           "Выберите частицу воды.");
    Cluster out;
    out.mass = s.c.mass;
    out.box = s.c.box;
    out.boundary = s.c.boundary;
    out.origin = xyz(s.bodies[index].position);
    auto types = composition(out.mass);
    auto displacement = [&](V d) {
        if (out.boundary == AX_PERIODIC)
            for (int k = 0; k < 3; k++)
                d[k] = std::remainder(d[k], out.box);
        return d;
    };
    std::vector<std::pair<double, size_t>> candidates;
    for (size_t i = 0; i < s.bodies.size(); i++) {
        auto v = displacement(xyz(s.bodies[i].position) - out.origin);
        if (v.norm() < 3.55)
            candidates.push_back({v.norm(), i});
    }
    std::sort(candidates.begin(), candidates.end());
    int n = std::min(int(candidates.size()), std::clamp(neighbors + 1, 1, 5));
    std::vector<V> centers;
    for (int k = 0; k < n; k++) {
        auto b = s.bodies[candidates[k].second];
        out.sites.push_back(b);
        centers.push_back(displacement(xyz(b.position) - out.origin));
    }
    // A one-site water model contains no orientations. Generate a plausible
    // initial geometry, minimizing contacts and favouring donor directions
    // towards nearby sites. A subsequent xTB minimization is optional.
    double theta = 104.52 * std::numbers::pi / 180.;
    for (int k = 0; k < n; k++) {
        V center = centers[k], v = xyz(out.sites[k].velocity);
        double best = 1.e30;
        std::array<V, 3> chosen{};
        for (int i = 0; i < 64; i++) {
            double z = (i + .5) / 32. - 1., r = std::sqrt(1 - z * z), phi = 2.399963229728653 * i;
            V u(r * std::cos(phi), r * std::sin(phi), z), normal(-std::sin(phi), std::cos(phi), 0);
            for (int j = 0; j < 8; j++) {
                double rot = j * .25 * std::numbers::pi;
                V q = u * std::cos(theta) +
                      (normal * std::cos(rot) + u.cross(normal) * std::sin(rot)) * std::sin(theta);
                V a = u * .9572, b = q * .9572;
                V o = center -
                      (a * chem::elements[types[1]].mass + b * chem::elements[types[2]].mass) / out.mass;
                std::array<V, 3> pos = {o, o + a, o + b};
                double cost = 0;
                for (int l = 0; l < n; l++)
                    if (l != k) {
                        V delta = centers[l] - o;
                        auto direction = delta.unit();
                        cost -= std::pow(std::max({0., direction.dot(u), direction.dot(q)}), 8);
                        for (int h : {1, 2})
                            cost += 185 * std::pow(std::max(0., 1.62 - (pos[h] - centers[l]).norm()), 2);
                    }
                for (auto &other : out.atoms)
                    for (int t = 0; t < 3; t++) {
                        double margin = other.z() == 8 ? (t ? 1.62 : 2.35) : (t ? 1.55 : 1.62);
                        double d = (pos[t] - other.r).norm();
                        if (d < margin)
                            cost += 220 * (margin - d) * (margin - d);
                    }
                if (cost < best) {
                    best = cost;
                    chosen = pos;
                }
            }
        }
        for (int j = 0; j < 3; j++)
            out.atoms.push_back({types[j], chosen[j], v});
    }
    chem::validate(out.atoms);
    return out;
}
std::vector<ax_body> Cluster::collapse(const chem::Workshop &w) const {
    ensure(w.atoms.size() == atoms.size() && atoms.size() == sites.size() * 3, "Состав фрагмента изменился.");
    auto out = sites;
    for (size_t k = 0; k < sites.size(); k++) {
        int i = int(3 * k);
        bool original = true;
        V p{}, v{};
        for (int j = i; j < i + 3; j++) {
            auto &a = w.atoms[j];
            ensure(a.type == atoms[j].type, "Изотопы или порядок атомов изменились.");
            if (a.r != atoms[j].r || a.v != atoms[j].v)
                original = false;
            // Restrict displacements, so a positional edit cannot perturb
            // untouched components of the velocity through roundoff.
            p = p + (a.r - atoms[j].r) * a.mass();
            v = v + (a.v - atoms[j].v) * a.mass();
        }
        double total = validate(w.atoms, w.surface, i, i + 1, i + 2);
        ensure(std::abs(total - mass) < 1.e-6, "Масса молекулы изменилась.");
        if (!original) {
            V center = xyz(sites[k].position) + p / total;
            if (boundary == AX_PERIODIC)
                for (int j = 0; j < 3; j++)
                    center[j] = std::remainder(center[j], box);
            out[k].position = xyz(center);
            out[k].velocity = xyz(xyz(sites[k].velocity) + v / total);
        }
    }
    return out;
}
} // namespace matter
