#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <string>
#include <stdexcept>

namespace chem {
constexpr int capacity = 32;
constexpr double bohr = .529177210903, hartree = 27.211386245988, amu = 103.64269652680505;
constexpr double debye = 2.541746473, kb = 8.617333262145e-5;

struct V {
    std::array<double, 3> data{};
    V() = default;
    V(double x, double y, double z) : data{x, y, z} {}
    double operator[](int i) const { return data[i]; }
    double &operator[](int i) { return data[i]; }
    V operator+(V v) const { return {data[0] + v[0], data[1] + v[1], data[2] + v[2]}; }
    V operator-(V v) const { return {data[0] - v[0], data[1] - v[1], data[2] - v[2]}; }
    V operator*(double f) const { return {data[0] * f, data[1] * f, data[2] * f}; }
    V operator/(double f) const { return *this * (1 / f); }
    double dot(V v) const { return data[0] * v[0] + data[1] * v[1] + data[2] * v[2]; }
    V cross(V v) const {
        return {data[1] * v[2] - data[2] * v[1], data[2] * v[0] - data[0] * v[2],
                data[0] * v[1] - data[1] * v[0]};
    }
    double norm() const { return std::sqrt(dot(*this)); }
    V unit() const { return *this / std::max(1e-14, norm()); }
    bool operator==(const V &) const = default;
};
struct Element {
    int z;
    const char *symbol;
    const char *name;
    double mass, radius;
    const char *color;
};
inline constexpr Element elements[] = {{1, "H", "Водород", 1.00782503223, .242, "#ddeafa"},
                                       {1, "D", "Дейтерий", 2.01410177812, .257, "#92ffe6"},
                                       {6, "C", "Углерод", 12.0, .402, "#5e7da2"},
                                       {7, "N", "Азот", 14.00307400443, .371, "#507eff"},
                                       {8, "O", "Кислород", 15.99491461957, .355, "#ff514d"},
                                       {9, "F", "Фтор", 18.99840316273, .342, "#97de77"},
                                       {6, "13C", "Углерод-13", 13.00335483507, .402, "#91a0cc"},
                                       {7, "15N", "Азот-15", 15.00010889888, .371, "#747bf0"},
                                       {8, "18O", "Кислород-18", 17.99915961286, .355, "#ff935e"}};
struct Atom {
    int type = 0;
    V r, v;
    bool fixed = false;
    const Element &element() const { return elements[type]; }
    double mass() const { return element().mass; }
    int z() const { return element().z; }
    int valence() const { return z() == 1 ? 1 : z() - 2; }
    bool operator==(const Atom &) const = default;
};
using Atoms = std::vector<Atom>;
struct Result {
    double energy = 0;
    std::vector<V> forces;
    V dipole;
    std::vector<double> charges, orders, levels, occ, coeff, overlap, P;
    int homo = -1;
    double order(int i, int j) const { return orders.at(i * forces.size() + j); }
    double maxForce(const Atoms &a) const {
        double f = 0;
        for (size_t i = 0; i < a.size(); ++i)
            if (!a[i].fixed)
                f = std::max(f, forces.at(i).norm());
        return f;
    }
};
void validate(const Atoms &a);
Result evaluate(const Atoms &a, int model = 2);
} // namespace chem
