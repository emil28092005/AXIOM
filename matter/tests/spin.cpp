#include "sim.hpp"
#include <iostream>
#include <iomanip>
#include <set>
using namespace ax;
int main() {
    try {
        constexpr double grid[][2] = {
#include "h2.inc"
        };
        auto c = defaults(AX_HYDROGEN, AX_EMPTY, 0);
        World w(c);
        ax_body points[3]{};
        points[1].position.x = .74;
        points[2].position.x = 1.99;
        w.replace(points, 2);
        w.analyze();
        require(std::abs(w.potential - grid[49][0]) < 1.e-12 && w.stats.domains == 1, "H2 curve");
        w.replace(points, 3);
        double avg = 0, js = 0, j2 = 0;
        for (auto k : {49, 100, 174}) {
            double j = .5 * (grid[k][1] - grid[k][0]);
            avg += .5 * (grid[k][1] + grid[k][0]);
            js += j;
            j2 += j * j;
        }
        double expected = avg - std::sqrt(1.5 * j2 - .5 * js * js);
        require(std::abs(w.potential - expected) < 1.e-11, "Three-spin doublet");
        c = defaults(AX_HYDROGEN, AX_CLOUD, 8);
        c.box *= .88;
        c.temperature = 410;
        World h(c);
        h.analyze();
        require(h.stats.domains == 0, "Start with separate H");
        auto f = h.f;
        auto x = h.x;
        double worst = 0;
        for (u32 i = 0; i < 8; i++) {
            double eps = 2.e-6;
            h.x = x;
            h.x[i].x -= eps;
            h.force();
            double e = h.potential;
            h.x = x;
            h.x[i].x += eps;
            h.force();
            worst = std::max(worst, std::abs((e - h.potential) / (2 * eps) - f[i].x));
        }
        std::cout << "H8 gradient error " << worst << " eV/A\n";
        require(worst < 2.e-7, "Hellmann-Feynman forces");
        h.x = x;
        h.force();
        h.bath(300, 7);
        double initial = h.potential + h.kinetic();
        h.advance(15500);
        auto pairs = [&]() {
            std::set<std::pair<u32, u32>> result;
            for (auto p : h.bonds)
                if (p.bound)
                    result.emplace(p.first, p.second);
            return result;
        };
        auto ids = pairs();
        require(ids.size() == 4, "No H2 capture");
        double E = h.potential + h.kinetic();
        std::cout << "Capture bath " << h.heat << " eV, corrected energy change " << E - h.heat - initial
                  << " eV\n";
        require(std::abs(E - h.heat - initial) < .02 && h.heat < -16, "Accounting for heat of capture");
        h.bath(300, 0);
        double maxError = 0;
        for (int i = 0; i < 5250; i++) {
            h.advance(1);
            require(pairs() == ids, "H pair did not survive isolation");
            maxError = std::max(maxError, std::abs(h.kinetic() + h.potential - E));
        }
        std::cout << "H8 -> 4 H2: 5250/5250 isolated steps with same partners, max |E-E0| " << maxError
                  << " eV\n";
        require(maxError < .0002, "Hydrogen energy drift");
        // A hot isolated control is particularly sensitive to force-kick
        // timing when the nuclei reflect from the walls.
        c.seed = 1;
        c.tau = 0;
        World hot(c);
        auto e = hot.potential + hot.kinetic();
        double maximum = 0;
        for (int i = 0; i < 830; ++i) {
            hot.advance(25);
            maximum = std::max(maximum, std::abs(hot.potential + hot.kinetic() - e));
        }
        std::cout << "Hot H max wall error " << maximum << " eV\n";
        require(maximum < .009, "H wall impulses");
        auto single = defaults(AX_HYDROGEN, AX_EMPTY, 0);
        single.tau = 0;
        World b(single);
        const double half = single.box * .5;
        ax_body site{};
        site.position = {half, half, half};
        site.velocity = {.04, .02, .03};
        b.replace(&site, 1);
        b.advance(1);
        require(norm(b.v[0] + site.velocity) < 1.e-14 &&
                    norm(b.x[0] - site.position + site.velocity * single.step) < 1.e-12,
                "Simultaneous corner impacts");
        ax_body two[2]{};
        two[0].position.x = half;
        two[1].position.x = half - .6;
        b.replace(two, 2);
        b.advance(1);
        require(b.x[0].x == half && b.v[0].x == 0 && b.v[1].x < 0, "Reaction at rest");
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
