#pragma once
#include "sim.hpp"
#include "axiom_wave.h"
namespace ax {
// Staggered finite differences. Velocities are multiplied by Z=rho*c
// so both fields have units Pa. The last row/column and solid faces carry
// exactly zero flux. A zero ghost ring allows branch-free interior loops.
struct Wave {
    ax_wave_config cfg;
    u32 w, h, stride;
    u64 steps = 0;
    double speed, c;
    std::vector<uint8_t> solid;
    std::vector<double> p, u, v, keep, right, down;
    explicit Wave(ax_wave_config);
    void reset(int clear);
    void disk(double x, double y, double radius, int fill);
    void pulse(double x, double y, double sigma, double value);
    void advance(u32 n, u32 x, u32 y, double *trace, u32 capacity);
    ax_wave_stats stats() const;
    void read(double *field, uint8_t *mask, u32 size) const;

  private:
    u32 at(u32 x, u32 y) const { return (1 + y) * stride + 1 + x; }
    void geometry();
    void sweep();
};
} // namespace ax
