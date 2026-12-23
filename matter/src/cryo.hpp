#pragma once
#include "para.hpp"
#include "axiom_motion.h"
namespace ax {
class Cryo {
    static constexpr int N = AX_MOLECULES;
    using Values = std::array<double, N>;
    using Ring = std::array<Vec, AX_MAX_BEADS>;
    Random rng;
    u64 seed = 0;
    u32 lattice = 0;
    int P;
    double L, T, rho, shift, tail = 0;
    u64 sweeps = 0, moves = 0, accepted = 0, bridges = 0, rebuilt = 0;
    std::array<u32, 2 * N> proton{}, electron{};
    std::vector<std::array<Vec, N>> x;
    std::vector<std::array<Values, N>> cache;
    std::vector<Values> next;
    Ring proposed;
    Vec image(Vec a) const;
    Vec centre(int i) const;
    bool attempt(int id, int first, int length);
    void sweep();
    void setDensity(double density);

  public:
    explicit Cryo(ax_cryo_config c, const ax_motion_frame *carried = nullptr);
    void supply(int cell, const World &w, const ax_plasma *gas);
    void bath(double temperature);
    ax_cryo_config config() const { return {u32(P), lattice, seed, rho, T}; }
    size_t saveSize() const { return 604 + 768 * P; }
    std::vector<uint8_t> save() const;
    static Cryo load(std::span<const uint8_t> bytes);
    void refine();
    void run(u32 n);
    void reseed(u64 s);
    ax_volume_stats isobaric(u32 n, double MPa, double width);
    double logVolumeRatio(Cryo &trial, double nextDensity, double MPa) const;
    ax_sample sample() const;
    void scatter(const Vec *wave, double *out, u32 count) const;
    void read(Vec *out, u32 capacity) const;
    double pair(Vec delta, Vec *gradient = nullptr, double *virial = nullptr) const;
};
} // namespace ax
