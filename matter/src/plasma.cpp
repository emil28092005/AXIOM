#include "sim.hpp"
namespace ax {
namespace {
constexpr double ion = 13.59843460, mev = 510998.95069;
constexpr double c = 2.99792458e10, hc = 1239.8419843320026;
constexpr double threshold = 6.3043181e-18; // cm^2, hydrogenic 1s limit

// (nu/nu0)^2 sigma_PI(nu) / sigma_PI(nu0), in the dipole approximation.
// The analytic threshold limit avoids a 0/0 at zero relative energy.
double spectral(double kinetic) {
    if (kinetic == 0)
        return 1;
    double r = std::sqrt(kinetic / ion);
    return std::exp(4 * (1 - std::atan(r) / r)) / (-std::expm1(-2 * pi / r) * sq(1 + r * r));
}
double capture(double temperature) {
    // Fold the Milne inverse with a Maxwell velocity distribution. After
    // x=E/kT the integrable 1/v singularity cancels. Composite Simpson to
    // x=40 (dimensionless tail below exp(-40) since spectral <= 1).
    constexpr int n = 1536;
    constexpr double h = 40. / n;
    double kt = kb * temperature, sum = 1;
    for (int i = 1; i <= n; ++i) {
        double x = i * h;
        sum += (i == n ? 1 : i % 2 ? 4 : 2) * std::exp(-x) * spectral(kt * x);
    }
    return 2 * std::sqrt(2 / pi) * c * threshold * sq(ion / mev) * std::sqrt(mev / kt) * sum * h / 3;
}
u32 choose(Random &rng, u32 mask) {
    require(mask, "Empty reactant set");
    int n = int(rng.uniform() * std::popcount(mask));
    while (n-- > 0)
        mask &= mask - 1;
    return std::countr_zero(mask) + 1;
}
} // namespace
void inventory(const ax_plasma &g) {
    require(g.total >= 1 && g.total <= AX_MAX_H && g.atoms <= g.total, "Use 1..8 proton-electron pairs");
    require(g.emitted >= g.absorbed && g.emitted - g.absorbed == g.atoms && between(g.time_s, 0, 1.e40) &&
                std::isfinite(g.radiated_eV) && std::isfinite(g.kinetic_draw_eV),
            "Inconsistent gas counters");
    u32 taken = 0;
    for (u32 i = 0; i < AX_MAX_H; ++i) {
        u32 e = g.occupant[i];
        if (!e)
            continue;
        require(i < g.total && e <= g.total, "Unknown particle ID");
        u32 bit = 1u << (e - 1);
        require(!(taken & bit), "Electron already bound");
        taken |= bit;
    }
    require(u32(std::popcount(taken)) == g.atoms, "Missing bound electron");
}
ax_rates rates(const ax_plasma &g, const ax_radiation &light) {
    inventory(g);
    require(between(light.temperature, 100., 1.e5) && between(light.density_cm3, 1., 1.e15) &&
                between(light.energy_eV, 0., 200.) && between(light.flux_cm2_s, 0., 1.e25),
            "Radiation parameters outside range");
    ax_rates r{};
    r.alpha_cm3_s = capture(light.temperature);
    if (light.energy_eV >= ion)
        r.sigma_cm2 = threshold * spectral(light.energy_eV - ion) * sq(ion / light.energy_eV);
    double volume = g.total / light.density_cm3;
    r.captures_s = r.alpha_cm3_s * sq(g.total - g.atoms) / volume;
    r.ionizations_s = g.atoms * r.sigma_cm2 * light.flux_cm2_s;
    return r;
}
ax_transition transition(ax_plasma &g, const ax_radiation &light) {
    auto r = rates(g, light);
    double total = r.captures_s + r.ionizations_s;
    require(total > 0, "No further transitions", AX_IDLE);
    Random rng{g.random};
    ax_transition t{};
    t.wait_s = -std::log(rng.uniform()) / total;
    t.emission = rng.uniform() * total < r.captures_s;
    const u32 all = (1u << g.total) - 1;
    u32 occupied = 0, taken = 0;
    for (u32 i = 0; i < g.total; ++i)
        if (auto e = g.occupant[i]) {
            occupied |= 1u << i;
            taken |= 1u << (e - 1);
        }
    if (t.emission) {
        t.proton = choose(rng, all ^ occupied);
        t.electron = choose(rng, all ^ taken);
        // Condition on an actual capture. Faster electrons are less
        // likely to recombine, so an unweighted Maxwell draw is wrong.
        do {
            t.kinetic_eV = -kb * light.temperature * std::log(rng.uniform());
        } while (rng.uniform() > spectral(t.kinetic_eV));
        t.photon_eV = ion + t.kinetic_eV;
        g.occupant[t.proton - 1] = t.electron;
        ++g.atoms;
        ++g.emitted;
    } else {
        t.proton = choose(rng, occupied);
        t.electron = g.occupant[t.proton - 1];
        t.photon_eV = light.energy_eV;
        t.kinetic_eV = t.photon_eV - ion;
        g.occupant[t.proton - 1] = 0;
        --g.atoms;
        ++g.absorbed;
    }
    // Nonrelativistic, infinite-mass target for the photon balance.
    t.wavelength_nm = hc / t.photon_eV;
    g.random = rng.state;
    g.time_s += t.wait_s;
    g.radiated_eV += t.emission ? t.photon_eV : -t.photon_eV;
    g.kinetic_draw_eV += t.emission ? t.kinetic_eV : -t.kinetic_eV;
    inventory(g);
    return t;
}
} // namespace ax
