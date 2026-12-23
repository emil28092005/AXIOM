#pragma once
#include "command.hpp"

namespace layers {
// Paired repeats start at the same measured end of the warm classical
// search. The subsequent stream is deliberately independent of the search.
// Sampling stages here are identical to the interactive preparation.
inline int repeats(int argc, char **argv) {
    require(argc >= 3 && argc <= 5, "--study96 DIR [count [first-seed]]");
    const auto base = recall(argv[2], Search);
    int trials = argc >= 4 ? numeric<int>(argv[3]) : 64;
    u64 first = argc >= 5 ? numeric<u64>(argv[4]) : 950001;
    require(trials >= 1 && trials <= 4096 && first > 0 && first <= 9007199254740991ULL - trials,
            "Invalid replicate range");
    std::cout << "seed,glide,attempts,accepted,over_one_A,sequence,fcc,hcp,energy_K,axial,planar,peak,"
                 "final_rng\n";
    std::cout << std::setprecision(17);
    for (int k = 0; k < trials; k++)
        for (int attempts : {0, 48}) {
            auto q = base;
            q.rng.state = first + k;
            int accepted = 0, big = 0;
            quench(
                q, attempts,
                [&](int, int, const Slab &v) {
                    ++accepted;
                    big += norm(v.step) > 1.;
                },
                [](const Chain &) {});
            auto r = q.centres();
            auto code = analyze(q.box.L, r);
            auto local = Lattice(q.box.L, r);
            std::cout << first + k << ',' << attempts << ',' << attempts * totals[Quench] << ',' << accepted
                      << ',' << big << ',' << code.pattern << ',' << local.fcc << ',' << local.hcp << ','
                      << q.energy() << ',' << code.axial << ',' << code.planar << ','
                      << scan(q.box.L, r).front().intensity << ',' << q.rng.state << std::endl;
        }
    return 0;
}
} // namespace layers
