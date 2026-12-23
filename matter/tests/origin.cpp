#include "axiom.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#define TEST(t)                                                                                              \
    do {                                                                                                     \
        if (!(t))                                                                                            \
            throw std::runtime_error(#t);                                                                    \
    } while (0)
int main() {
    try {
        ax_plasma g{};
        ax_rates r{};
        ax_transition t{};
        ax_radiation a{10000, 1e11, 18, 0};
        TEST(!ax_plasma_begin(&g, 8, 31));
        double refs[] = {2.28e-13, 1.58e-13, 1.08e-13};
        for (int i = 0; i < 3; i++) {
            a.temperature = 5000 * (1 << i);
            TEST(!ax_plasma_rates(&g, &a, &r));
            auto err = std::abs(r.alpha_cm3_s / refs[i] - 1);
            std::printf("H 1s %g K  alpha=%.8g cm^3/s  reference=%.3g  error=%.5g%%\n", a.temperature,
                        r.alpha_cm3_s, refs[i], err * 100);
            TEST(err < .003);
            TEST(std::abs(r.captures_s / (8 * a.density_cm3 * r.alpha_cm3_s) - 1) < 1e-12);
        }
        ax_config c{};
        TEST(!ax_defaults(AX_HYDROGEN, AX_CLOUD, 8, &c));
        c.temperature = 410;
        c.box *= .88;
        TEST(!ax_confine(&g, &c));
        a.temperature = 10000;
        auto initial = g;
        for (unsigned i = 1; i <= 8; i++) {
            TEST(!ax_plasma_event(&g, &a, &t));
            TEST(t.emission && g.atoms == i && g.occupant[t.proton - 1] == t.electron);
            TEST(t.wait_s > 0 && t.wavelength_nm < 91.2 && t.photon_eV >= 13.59843460);
            TEST(std::abs(g.radiated_eV - g.kinetic_draw_eV - g.atoms * 13.59843460) < 1e-10);
        }
        std::printf("8 p + 8 e -> 8 H + 8 photons at %.6g s, E=%.8g eV, K=%.8g eV\n", g.time_s, g.radiated_eV,
                    g.kinetic_draw_eV);
        a.flux_cm2_s = 5e18;
        a.energy_eV = 13.59;
        auto saved = g;
        TEST(ax_plasma_event(&g, &a, &t) == AX_IDLE && std::memcmp(&saved, &g, sizeof(g)) == 0);
        std::unique_ptr<ax_world, decltype(&ax_destroy)> world(ax_confine(&g, &c), ax_destroy);
        TEST(world);
        a.energy_eV = 13.59843460;
        TEST(!ax_plasma_rates(&g, &a, &r) && std::abs(r.sigma_cm2 - 6.30432e-18) < 3e-24);
        a.energy_eV = 18;
        TEST(!ax_plasma_event(&g, &a, &t) && !t.emission && g.atoms == 7 && t.photon_eV == a.energy_eV);
        TEST(!g.occupant[t.proton - 1] && saved.occupant[t.proton - 1] == t.electron);
        TEST(std::abs(g.radiated_eV - g.kinetic_draw_eV - g.atoms * 13.59843460) < 1e-10);
        TEST(!ax_confine(&g, &c));
        g = saved;
        g.occupant[1] = g.occupant[0];
        TEST(ax_plasma_event(&g, &a, &t) == AX_INVALID);
        // Verify the exact waiting clock and the capture-conditioned spectrum
        // using a reference integral evaluated with an independent quadrature.
        a.flux_cm2_s = 0;
        TEST(!ax_plasma_rates(&initial, &a, &r));
        double sum = 0, k = 0;
        std::array<int, 8> histogram{};
        for (int i = 0; i < 10000; i++) {
            TEST(!ax_plasma_begin(&g, 8, 40000 + i));
            TEST(!ax_plasma_event(&g, &a, &t));
            sum += t.wait_s * r.captures_s;
            k += t.kinetic_eV;
            histogram.at(t.electron - 1)++;
        }
        std::printf("mean scaled waiting time=%.7g  mean relative KE=%.7g eV\n", sum / 10000, k / 10000);
        TEST(std::abs(sum / 10000 - 1) < .035 && std::abs(k / 10000 - .828) < .03);
        for (int n : histogram)
            TEST(n > 1100 && n < 1400);
        ax_stats s{};
        TEST(!ax_observe(world.get(), &s) && s.count == 8 && !s.domains);
        TEST(!ax_bath(world.get(), 300, 7) && !ax_step(world.get(), 15500));
        TEST(!ax_bath(world.get(), 300, 0) && !ax_step(world.get(), 5250));
        TEST(!ax_observe(world.get(), &s) && s.count == 8 && s.domains == 4);
        std::array<ax_body, 8> bodies{};
        TEST(!ax_read(world.get(), bodies.data(), 8));
        for (unsigned i = 0; i < 8; i++)
            TEST(bodies[i].id == i + 1 && saved.occupant[i] > 0);
        std::printf("8 neutral H -> 4 H2, validated proton and electron inventory\n");
    } catch (const std::exception &e) {
        std::fprintf(stderr, "%s: %s\n", e.what(), ax_error());
        return 1;
    }
}
