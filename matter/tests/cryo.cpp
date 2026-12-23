#include "cryo.hpp"
#include <iostream>
#include <limits>
#include <numeric>
using namespace ax;
int main() {
    try {
        Cryo classical({1, 1, 7, .0315, 21});
        auto s = classical.sample();
        require(s.bragg > .9999999 && std::abs(s.q6 - .5745242597140697) < 1.e-10, "Ideal FCC order");
        require(s.radius_A == 0 && s.kinetic_K == 31.5 && s.thermo_K == 31.5, "Classical energy");
        auto L = s.box;
        for (Vec a : std::array<Vec, 3>{{{1.53, 2.1, 1.76}, {-.49 * L, 1.73, 2.11}, {.52 * L, .7, 1.93}}}) {
            Vec g;
            double w;
            double v = classical.pair(a, &g, &w);
            require(std::abs(classical.pair(a + Vec{L, -2 * L, 3 * L}) - v) < 1.e-10, "Periodic energy");
            Vec d{.31, .89, -.62};
            double h = 1.e-5;
            double dv = (classical.pair(a + d * h) - classical.pair(a - d * h)) / (2 * h);
            require(std::abs(dv - dot(g, d)) < 1.e-6, "Periodic gradient");
            // Independent enumeration of all translations within L.
            double reference = 0;
            for (int i = -2; i <= 2; ++i)
                for (int j = -2; j <= 2; ++j)
                    for (int k = -2; k <= 2; ++k) {
                        double r = norm(a + Vec{L * i, L * j, L * k});
                        if (r < L)
                            reference += potentialSG(r) - potentialSG(L);
                    }
            require(std::abs(reference - v) < 1.e-10, "Periodic image sum");
        }
        Cryo A({8, 0, 131, .0315, 30}), B({8, 0, 131, .0315, 30});
        A.run(60);
        B.run(12);
        B.run(48);
        std::vector<Vec> p(32 * 8), q(p.size());
        A.read(p.data(), p.size());
        B.read(q.data(), q.size());
        for (size_t i = 0; i < q.size(); i++)
            require(length2(p[i] - q[i]) == 0, "Batching changed the Markov chain");
        s = A.sample();
        require(s.sweeps == 60 && s.radius_A > .2 && s.radius_A < .7, "Path delocalization");
        A.refine();
        q.resize(p.size() * 2);
        A.read(q.data(), q.size());
        for (size_t i = 0; i < p.size(); i++)
            require(length2(p[i] - q[2 * i]) == 0, "Refined path lost original bead");
        A.run(50);
        s = A.sample();
        require(s.beads == 16 && s.sweeps == 50 && std::isfinite(s.kinetic_K), "Quantum refinement");
        auto state = A.save();
        auto restored = Cryo::load(state);
        require(restored.save() == state, "Quantum checkpoint");
        A.run(73);
        restored.run(73);
        require(A.save() == restored.save(), "Quantum checkpoint continuation");
        state[403] ^= 2;
        bool corrupt = false;
        try {
            auto invalid = Cryo::load(state);
        } catch (Fault &e) {
            corrupt = e.code == AX_BAD_SAVE;
        }
        require(corrupt, "Corrupted sample accepted");
        // Compare the two different estimators of K, only after equilibrating.
        Cryo test({16, 1, 127, .0261, 10});
        test.run(150);
        double k = 0, t = 0;
        for (int i = 0; i < 240; ++i) {
            test.run(2);
            auto obs = test.sample();
            k += obs.kinetic_K;
            t += obs.thermo_K;
        }
        std::cout << "16-bead solid at 10 K, K_CV=" << k / 240 << " K K_TH=" << t / 240 << " K\n";
        require(k / 240 > 48 && k / 240 < 80 && std::abs(k - t) / 240 < 5, "Kinetic estimators disagree");
        // Compare the log Jacobian against integrated energies, including
        // all images and the density-dependent tail. The action of each
        // free ring and the fractional coordinates must be preserved.
        for (int slices : {1, 16, 64}) {
            Cryo source({unsigned(slices), 1, 19, .028, 13});
            source.run(6);
            Cryo trial(source), back(source);
            const double pressure = 16., rho = .026;
            const auto before = source.sample();
            const auto forward = source.logVolumeRatio(trial, rho, pressure);
            const auto after = trial.sample();
            const auto reverse = trial.logVolumeRatio(back, source.config().density, pressure);
            const double dV = 32 * (1. / rho - 1. / source.config().density);
            const double expected =
                33 * std::log(.028 / rho) -
                (32 * (after.potential_K - before.potential_K) + pressure * dV / 13.80649) / 13.;
            require(std::isfinite(forward) && std::abs(forward + reverse) < 2e-8 &&
                        std::abs(expected - forward) < 2e-8,
                    "NPT measure, action or volume reversibility");
            require(std::abs(before.radius_A - after.radius_A) < 1.e-10 &&
                        std::abs(before.thermo_K - after.thermo_K) < 1.e-8,
                    "Volume move changed a free ring");
            for (int j = 0; j < 32; ++j)
                require(norm(before.centroid[j] * (1. / before.box) - after.centroid[j] * (1. / after.box)) <
                            1.e-12,
                        "Centroid scale");
            auto start = source.save();
            try {
                source.isobaric(1, -1, .1);
                require(false, "Accepted negative pressure", AX_ERROR);
            } catch (Fault &e) {
                require(e.code == AX_INVALID && source.save() == start, "Invalid pressure mutated state");
            }
            auto one = source.isobaric(40, pressure, .03);
            auto copy = Cryo::load(start);
            auto first = copy.isobaric(13, pressure, .03);
            auto resume = Cryo::load(copy.save());
            auto last = resume.isobaric(27, pressure, .03);
            require(one.accepted > 0 && one.accepted == first.accepted + last.accepted &&
                        std::abs(one.mean_volume_A3 * 40 - 13 * first.mean_volume_A3 -
                                 27 * last.mean_volume_A3) < 1.e-8 &&
                        one.variance_volume_A6 > 0 && resume.save() == source.save(),
                    "NPT checkpoint or batch dependence");
            auto old = resume.sample();
            resume.reseed(771);
            require(resume.sample().sweeps == 0 && resume.sample().bragg == old.bragg &&
                        resume.config().seed == 771,
                    "RNG branch changed geometry");
        }
        bool caught = false;
        try {
            test.bath(std::numeric_limits<double>::quiet_NaN());
        } catch (Fault &e) {
            caught = e.code == AX_INVALID;
        }
        require(caught, "Non-finite bath temperature");
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
