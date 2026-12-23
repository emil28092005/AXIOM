#include "hydrogen.h"
#include <cstdio>
#include <cstdlib>
#include <exception>
void check(bool value, const char *reason) {
    if (!value) {
        std::fprintf(stderr, "Failure: %s\n", reason);
        std::exit(1);
    }
}
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Hydrogen h;
    h.setHigh(true);
    std::printf("cc-pVQZ minimum %.10f Å  %.10f eV\n", h.minimum, h.interp(h.minimum, 4));
    check(std::abs(h.minimum - .74186) < .00003, "cc-pVQZ minimum");
    check(std::abs(h.interp(h.minimum, 4) + 4.7322) < .0002, "cc-pVQZ binding");
    QFile f(":/tests/probes.csv");
    check(f.open(QIODevice::ReadOnly), "Missing off-grid reference");
    f.readLine();
    double energyError = 0, relative = 0, densityError = 0, deltaError = 0;
    int count = 0;
    while (!f.atEnd()) {
        auto cols = f.readLine().trimmed().split(',');
        if (cols.size() < 2)
            continue;
        check(cols.size() == 8, "Invalid probes");
        double x = cols[1].toDouble(), y = cols[2].toDouble();
        for (int spin = 0; spin <= 1; spin++) {
            h.triplet = spin;
            h.place(cols[0].toDouble());
            double actual = h.density(x, y, 0, false) * std::pow(h.a0, 3);
            double expected = cols[3 + spin].toDouble();
            relative = std::max(relative, std::abs(actual - expected) / expected);
            densityError = std::max(densityError, std::abs(actual - expected));
            double change = h.density(x, y, 0, true) * std::pow(h.a0, 3);
            deltaError = std::max(deltaError, std::abs(change - expected + cols[5].toDouble()));
            energyError = std::max(energyError, std::abs(h.potential() - cols[6 + spin].toDouble()));
            count++;
        }
    }
    std::printf("Probes %d. Worst abs. U error %.8g eV; rho %.8g e/bohr^3; delta %.8g e/bohr^3; relative "
                "rho %.8g\n",
                count, energyError, densityError, deltaError, relative);
    check(count == 1118 && relative < 1.e-4 && densityError < 3.e-6 && deltaError < 3.e-6 &&
              energyError < 1.5e-5,
          "Off-grid values");
    double maxVolume = 0, maxShadow = 0;
    for (int j = 0; j < 2; j++) {
        h.triplet = j;
        for (double distance : {.25, .476, h.minimum, 1.423, 3.208, 5.25}) {
            h.place(distance);
            double integral = 0., delta = 0.;
            // Volume in both half-spaces. Cylindrical coordinates around the bond.
            for (int i = 0; i < 320; i++)
                for (int k = 0; k < 180; k++) {
                    double x = (i + .5) * .04, s = (k + .5) * .04;
                    double dv = 4. * 3.141592653589793 * s * .04 * .04 * std::pow(h.a0, 3);
                    integral += dv * h.density(x, s, 0, false);
                    delta += dv * h.density(x, s, 0, true);
                }
            maxVolume = std::max(maxVolume, std::abs(integral - 2));
            maxShadow = std::max(maxShadow, std::abs(delta));
        }
    }
    std::printf("Density integrals: charge deviation %.8g, difference integral %.8g\n", maxVolume,
                maxShadow);
    check(maxVolume < .003 && maxShadow < .001, "Electron count on cc-pVQZ");
    double worstBalance = 0;
    for (int spin = 0; spin < 2; spin++)
        for (double v : {.08, .20, .35})
            for (double g : {0., .003, .01, .16}) {
                h.incident = v;
                h.friction = g;
                h.bath = g > 0;
                h.triplet = spin;
                h.collide();
                double closest = h.r;
                for (int step = 0; step < 150001 && !h.ended; step++) {
                    h.advance(1);
                    check(std::isfinite(h.total()) && h.released >= 0, "Invalid collision state");
                    closest = std::min(closest, h.r);
                    worstBalance =
                        std::max(worstBalance, std::abs(h.total() + h.released - h.launchEnergy));
                }
                if (v == .08 || (!spin && g == .01))
                    std::printf("spin=%d speed=%.2f g=%.3f time %.3f fs  R %.8g, closest %.8g Å, E %.8f Q "
                                "%.8f eV\n",
                                spin, v, g, h.time, h.r, closest, h.total(), h.released);
                check(h.ended && closest > h.minR, "Invalid trajectory");
                if (spin || g == 0. || (g == .01 && v == .35))
                    check(h.r >= h.maxR && h.total() > 0, "Expected separation");
                if (!spin && (g == .16 || (g == .01 && v == .08)))
                    check(h.total() < 0, "Expected association");
            }
    std::printf("24 collision tests. Max absolute energy balance error %.8g eV\n", worstBalance);
    check(worstBalance < 5.e-5, "Energy balance");
    h.setHigh(false);
    check(std::abs(h.minimum - .7348653) < 2e-6, "Basis switch restores STO-3G");
}
