#pragma once
#include "sim.hpp"
#include "axiom_cluster.h"

namespace ax {
double potentialSG(double r);
double dimer(u32 stride);

class Projector {
    using Sites = std::array<Vec, 4>;
    struct Walker {
        Sites position{}, drift{}, ancestor{};
        double logWave = 0, energy = 0, weight = 1;
    };
    ax_projector config;
    Random rng;
    std::vector<Walker> pop, next;
    std::array<double, AX_DISTANCE_BINS> hist{};
    std::vector<ax_pose> ensemble;
    double m2 = 0, radial = 0;
    u64 pairs = 0;
    u32 lag = 0, left = 0;
    int n = 0;
    double tau = 0, coeff = 0;
    bool evaluate(Walker &w);
    bool propose(Walker &w);
    double resample();
    void picture();
    void block();

  public:
    ax_estimate summary{};
    Projector(ax_projector c, const World *source);
    void run(u32 blocks);
    void distances(double *out, u32 capacity) const;
    void poses(ax_pose *out, u32 capacity) const;
};
} // namespace ax
