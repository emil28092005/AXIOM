#pragma once
#include "molecule.h"
namespace chem {
struct Mode {
    // Negative value denotes an imaginary frequency. Vectors are normalized
    // to unit mass norm, intensity is |d(mu)/dQ|^2 before display scaling.
    double frequency = 0, intensity = 0;
    std::vector<V> displacement;
    double peak() const;
    double period() const;
};
struct Harmonics {
    static constexpr double defaultStep = .002;
    Atoms reference;
    int model = 0, column = 0, rigidRank = 0;
    double spacing = defaultStep, asymmetry = 0;
    std::vector<double> hessian;
    std::vector<V> dipoleGradient;
    std::vector<Mode> modes;
    bool matches(const Atoms &, int level) const;
    void begin(const Atoms &, int level, double dx = defaultStep);
    bool nextColumn();
    void diagonalize(const Atoms &);
    bool ready() const { return !modes.empty(); }
};
int waterKind(const Atoms &);
int waterMode(const Atoms &, const Mode &);
double waterReference(int kind, int mode);
} // namespace chem
