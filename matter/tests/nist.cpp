#include "sim.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
using namespace ax;
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    constexpr double energy[] = {-3870.9, -620.12, -1021., -15.001};
    constexpr double virial[] = {317.54, -445.33, -935.78, -43.096};
    constexpr double digits[] = {.0501, .00501, .0501, .000501};
    for (int k = 0; k < 4; k++) {
        World w;
        std::ifstream input(std::string(argv[1]) + "/" + std::to_string(k + 1) + ".txt");
        int n = 0, id;
        double X, Y, Z;
        if (!(input >> X >> Y >> Z >> n) || n < 1 || X != Y || Y != Z)
            return 3;
        w.config = defaults(AX_ARGON, AX_EMPTY, n);
        w.config.boundary = AX_PERIODIC;
        w.config.box = X * w.mat().sigma;
        for (int i = 1; i <= n; ++i) {
            Vec p{};
            if (!(input >> id >> p.x >> p.y >> p.z) || id != i)
                return 4;
            w.x.push_back(p * w.mat().sigma);
        }
        w.force();
        double e = w.potential / w.mat().epsilon, v = w.virial / w.mat().epsilon;
        std::cout << std::setprecision(10) << "NIST " << k + 1 << " n=" << n << " U*=" << e << " W*=" << v
                  << "\n";
        if (std::abs(e - energy[k]) > digits[k] || std::abs(v - virial[k]) > (k == 3 ? .000501 : .00501))
            return 5;
    }
}
