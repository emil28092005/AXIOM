#include "hydrogen.h"
#include <cstdio>
#include <cstdlib>
void check(bool ok, const char *explanation) {
    if (!ok) {
        std::fprintf(stderr, "Failure: %s\n", explanation);
        std::exit(1);
    }
}
int main(int argc, char **argv) {
    QCoreApplication a(argc, argv);
    Hydrogen h;
    check(std::abs(h.minimum - .7348653) < 2.e-6, "Position of energy minimum");
    check(std::abs(h.interp(h.minimum, 4) + 5.5549964) < 2.e-6, "Depth of well");
    check(std::abs(h.reducedMass - 52.1984) < 1.e-3, "Mass unit");
    for (int j = 0; j < 2; j++) {
        h.triplet = j;
        for (int step = 1; step < 1000; step++) {
            double x = .25 + step * .005;
            h.place(x);
            double eps = 1e-6;
            double finite = (h.interp(x - eps, 4 + j) - h.interp(x + eps, 4 + j)) / (2 * eps);
            check(std::abs(finite - h.force()) < 5e-5, "Force from gradient");
        }
        for (double r : {.25, .7348653, 1.5, 3.2, 5.25}) {
            h.place(r);
            // Volume integral in cylindrical coordinates about the bond axis.
            // dV = 2 pi s ds dx, grid in a0. The density function returns e/angstrom^3.
            double integral = 0, delta = 0;
            for (int i = 0; i < 240; i++)
                for (int k = 0; k < 120; k++) {
                    double x = (i + .5) * .05, s = (k + .5) * .06;
                    double dv = 4. * 3.141592653589793 * s * .05 * .06 * std::pow(h.a0, 3);
                    integral += dv * h.density(x, s, 0, false);
                    delta += dv * h.density(x, s, 0, true);
                }
            check(std::abs(integral - 2) < .003 && std::abs(delta) < .001, "Two-electron density");
        }
        for (int t = 0; t < 2; t++) {
            h.bath = t;
            h.collide();
            double drift = 0, closest = h.r, heat = 0;
            int steps = 0;
            while (!h.ended && steps < 155000) {
                h.advance(1);
                ++steps;
                drift = std::max(drift, std::abs(h.total() + h.released - h.launchEnergy));
                closest = std::min(closest, h.r);
                check(h.released + 1.e-13 >= heat && h.kinetic() >= 0, "Energy sink must not add heat");
                heat = h.released;
            }
            std::printf("%s spin=%d bath=%d  end %.3f fs R %.6f A minR %.5f E %.7f eV Q %.7f eV max drift "
                        "%.8g eV\n",
                        qPrintable(h.backend), j, t, h.time, h.r, closest, h.total(), h.released, drift);
            check(h.ended && steps < 155000 && drift < 1.2e-5, "Convergence or energy balance");
            if (!j && t)
                check(h.total() < 0 && std::abs(h.r - h.minimum) < .002, "Damped capture");
            else
                check(h.r == h.maxR && h.total() > 0, "Scattering");
            if (j)
                check(closest > 2., "Triplet repulsion");
        }
    }
    for (double cosine : {-1., -.5, 0., .5, 1.}) {
        double norm = 0, change = 0, mean = 0;
        // Independent spatial integral of the 3D electronic packet.
        for (int i = 0; i < 500; i++)
            for (int j = 0; j < 180; j++) {
                double r = (i + .5) * .05, c = (j + .5) / 90. - 1.;
                double x = r * c, y = r * std::sqrt(1 - c * c);
                double dv = 2 * 3.141592653589793 * r * r * .05 / 90. * std::pow(h.a0, 3);
                double rho = h.coherent(x, y, 0, cosine, false);
                check(rho >= -1.e-12, "Negative electronic density");
                norm += dv * rho;
                mean += dv * x * rho;
                change += dv * h.coherent(x, y, 0, cosine, true);
            }
        check(std::abs(norm - 1.) < 3.e-5 && std::abs(change) < 1.e-11, "Electronic packet normalization");
        check(std::abs(mean - cosine * 256 / (243 * std::sqrt(2.))) < 3.e-5, "Analytic dipole expectation");
    }
    return 0;
}
