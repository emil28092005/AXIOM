#pragma once
#include "cryo.hpp"
namespace ax {
// These share the path sampler's interpolation, images and tail convention.
double sgPair(Vec nearest, double box, double shift, Vec &gradient);
double sgTail(double box, double shift, double density);
std::array<u32, 8> hydrogenSources(const World &world, const ax_plasma *gas);
class Motion {
    static constexpr int N = AX_MOLECULES;
    Motion() = default;
    ax_motion_frame s{};
    double shift = 0, tail = 0;
    void period(double L);
    void force();
    double kinetic() const;
    Vec mean() const;
    double relative(Vec drift) const;
    void relax(double dt, double temperature, double tau);
    void advance(u32 steps, double dt, double temperature, double tau);

  public:
    Motion(const std::array<const World *, AX_CELLS> &cells, const ax_plasma *gas, double gap);
    Motion(const ax_sample &start, double temperature, u64 seed);
    static constexpr size_t saveSize() { return 2100; }
    std::vector<uint8_t> save() const;
    static Motion load(std::span<const uint8_t> bytes);
    ax_motion_frame read() const;
    void run(u32 steps, double dt, double temperature, double tau);
    void resize(double length);
    void kick(u32 id, Vec delta);
    Cryo project(u32 beads, double temperature, u64 seed) const;
};
} // namespace ax
