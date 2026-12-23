#include "thermo.hpp"
#include <iostream>

namespace calor {
void close(double a, double b, double tol, const char *message) {
    if (!(std::abs(a - b) <= tol)) {
        std::cerr << message << "   " << std::setprecision(17) << a << "  expected  " << b << "\n";
        throw std::runtime_error(message);
    }
}
void registerSites() {
    Random random{329};
    const auto L = dimensions(.0261);
    for (auto sequence : {"ABABAB", "ACACAC", "ABCABC", "ACBACB", "ACABAB"}) {
        auto r = reference(L, sequence);
        for (int j = 0; j < 20; ++j) {
            Vec move = product(random.cube(), L);
            for (auto &p : r)
                p = image(p + move, L);
            for (int i = count - 1; i > 0; --i)
                std::swap(r[i], r[int(random.uniform() * (i + 1))]);
            Registry ref(L, r);
            require(ref.valid, "Registration of translated layers");
            close(ref.measure(L, r).maximum, 0., 1.e-10, "Perfect sites");
            auto test = r;
            Vec shift = product(random.cube(), L);
            for (auto &p : test)
                p = image(p + shift, L);
            Vec delta{.2, -.25, .04};
            test[9] += delta;
            test[7] -= delta;
            auto d = ref.measure(L, test);
            close(d.squared, 2 * length2(delta) / count, 1.e-12, "Registered displacement");
            close(d.maximum, norm(delta), 1.e-12, "Maximum");
            require(d.outside == 0, "Site threshold");
            std::swap(test[8], test[2]);
            require(ref.measure(L, test).outside == 2, "A site exchange must stay visible");
        }
    }
    Sites collapsed{};
    require(!Registry(L, collapsed).valid, "Degenerate sites");
    for (int i = 0; i < 4; i++)
        require(!Registry(L, disordered(L, random)).valid, "Disordered sample");
}
void energy() {
    const auto L = dimensions(.0261);
    Cell cell(L);
    auto r = reference(L, "ABABAB");
    Chain chain(cell, r, 16, 8.4, 177);
    close(chain.kinetic(), 1.5 * chain.T, 1.e-10, "Coincident beads");
    close(thermodynamic(chain), 1.5 * chain.T * chain.beads(), 1.e-10, "Zero spring energy");
    const double amplitude = .17;
    for (int k = 0; k < chain.beads(); k++)
        chain.positions[k][15].x += (k % 2 ? amplitude : -amplitude);
    close(thermodynamic(chain),
          1.5 * chain.T * chain.beads() - sq(chain.T * chain.beads() * amplitude) / (lambda * count),
          1.e-10, "Primitive derivative");
    chain.reset();
    Radial profile;
    for (int i = 0; i < 15; i++)
        chain.sweep();
    auto c = chain.centres();
    auto shift = [&](double d) {
        double V = 0.;
        for (const auto &row : chain.positions) {
            Sites p = row;
            for (int i = 0; i < count; ++i)
                p[i] += (row[i] - c[i]) * d;
            V += cell.energy(p);
        }
        return V / (count * chain.beads());
    };
    close(shift(0), chain.energy(), 1.e-9, "Cache");
    double eps = 2.e-6;
    close(chain.kinetic(), 1.5 * chain.T + (shift(eps) - shift(-eps)) / (4 * eps), 2.e-5,
          "Virial by finite differences");
    // Uniform translation of every ring by an integer multiple of L
    // must not change any derivative.
    double k = chain.kinetic(), kt = thermodynamic(chain);
    for (auto &row : chain.positions) {
        row[5] += L;
        row[24] -= L;
    }
    close(chain.kinetic(), k, 1.e-10, "Periodic virial energy");
    close(thermodynamic(chain), kt, 1.e-10, "Periodic spring energy");
    Chain initial(cell, r, 16, 5.0, 1);
    profile.sample(initial);
    const int first = int((L.x / 4) / Radial::width);
    require(profile.histogram[first] == u64(count * 6 * Radial::probes), "First shell multiplicity");
    for (int i = 0; i < first; i++)
        require(profile.histogram[i] == 0, "Empty short-range bins");
    auto half = prepare(chain, 12., .0223, 16, 581);
    close(half.box.density, .0223, 1.e-14, "Density");
    close(half.radius(), chain.radius() * std::sqrt(chain.T / half.T), 1.e-12, "Imaginary-time scaling");
}
} // namespace calor
int main() {
    try {
        calor::registerSites();
        calor::energy();
        std::cout << "Fixed-site mapping, translations, particle exchange, quantum kinetic energy, radial "
                     "counts OK\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
