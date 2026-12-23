#include "axiom_wave.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>
namespace {
void check(bool valid, const char *message) {
    if (!valid) {
        std::fprintf(stderr, "%s  %s\n", message, ax_error());
        std::exit(1);
    }
}
using Grid = std::unique_ptr<ax_wave, decltype(&ax_wave_destroy)>;
Grid grid(ax_wave_config cfg) {
    Grid g(ax_wave_create(&cfg), ax_wave_destroy);
    check(bool(g), "Create wave");
    return g;
}
ax_wave_stats inspect(ax_wave *g) {
    ax_wave_stats s;
    check(ax_wave_observe(g, &s) == AX_OK, "Observe");
    return s;
}
} // namespace
int main() {
    ax_wave_config c{160, 132, 0, .1, .036, 87.5, 179.2};
    auto g = grid(c);
    auto info = inspect(g.get());
    check(std::abs(info.speed_m_s - std::sqrt(179.2e6 / 87.5)) < 1e-8 && info.steps == 0, "SI units");
    check(ax_wave_pulse(g.get(), 52, 59, 2.4, 5000) == AX_OK, "Launch");
    const double e = inspect(g.get()).energy_J_m;
    check(e > 0, "Positive energy");
    std::vector<double> p(c.width * c.height);
    check(ax_wave_read(g.get(), p.data(), nullptr, p.size()) == AX_OK, "Read pressure");
    check(p[59 * 160 + 52] == 5000 && p[59 * 160 + 48] == p[59 * 160 + 56], "Centred pressure");
    std::vector<double> signal(160);
    check(ax_wave_advance(g.get(), 160, 122, 59, signal.data(), 159) == AX_FULL &&
              inspect(g.get()).steps == 0,
          "No partial work");
    check(ax_wave_advance(g.get(), 160, 122, 59, signal.data(), 160) == AX_OK, "Measure");
    int peak = int(std::max_element(signal.begin(), signal.end()) - signal.begin()) + 1;
    double estimated = .001 * 70 * c.dx_mm / (peak * c.dt_us * 1e-6);
    check(std::abs(estimated / info.speed_m_s - 1) < .035, "Time of flight");
    check(ax_wave_advance(g.get(), 840, 0, 0, nullptr, 0) == AX_OK, "Rigid evolution");
    auto end = inspect(g.get());
    check(std::abs(end.energy_J_m / e - 1) < 2e-11 && end.steps == 1000 && std::abs(end.time_us - 36) < 1e-10,
          "Energy in closed box");
    check(ax_wave_disk(g.get(), 80, 62, 7., 1) == AX_OK && inspect(g.get()).steps == 0, "Paint reflector");
    check(ax_wave_pulse(g.get(), 80, 62, 2.3, 8000) == AX_INVALID, "Obstructed emitter");
    for (unsigned y = 0; y < c.height; y += 6)
        check(ax_wave_disk(g.get(), 80, y, 5., 1) == AX_OK, "Paint wall");
    check(ax_wave_pulse(g.get(), 24, 61, 2.55, 8000) == AX_OK, "Test wall");
    check(ax_wave_advance(g.get(), 500, 105, 73, nullptr, 0) == AX_OK, "Wall evolution");
    std::vector<uint8_t> solid(p.size());
    check(ax_wave_read(g.get(), p.data(), solid.data(), p.size()) == AX_OK, "Read wall");
    for (unsigned y = 0; y < c.height; ++y) {
        check(solid[y * c.width + 80] == 1, "Wall has a hole");
        for (unsigned x = 80; x < c.width; ++x)
            check(p[y * c.width + x] == 0, "Flux through rigid wall");
    }
    check(ax_wave_reset(g.get(), 1) == AX_OK && inspect(g.get()).energy_J_m == 0, "Erase");
    c.sponge = 16;
    g = grid(c);
    check(ax_wave_pulse(g.get(), 80, 66, 2.4, 5000) == AX_OK, "Test absorption");
    check(ax_wave_advance(g.get(), 840, 0, 0, nullptr, 0) == AX_OK, "Absorption");
    double fraction = inspect(g.get()).energy_J_m / e;
    check(fraction < .02, "Absorbing rim");
    c.dt_us = .1;
    check(!ax_wave_create(&c), "CFL limit");
    c.dt_us = .03;
    c.width = 0xffffffff;
    check(!ax_wave_create(&c), "Overflow guard");
    std::printf("Acoustic grid: time of flight %.2f (target %.2f) m/s, energy drift %.2g, residual %.2g\n",
                estimated, info.speed_m_s, end.energy_J_m / e - 1, fraction);
}
