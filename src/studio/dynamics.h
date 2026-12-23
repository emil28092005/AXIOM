#pragma once
#include "molecule.h"
#include <QProcess>

namespace chem {
double kinetic(const Atoms &);
V momentum(const Atoms &);
int degrees(const Atoms &);
double temperatureOf(const Atoms &);
void thermalize(Atoms &, double kelvin, unsigned seed);
class Integrator {
    QProcess kernel;
    double half(Atoms &, const Result &, int phase, double dt, double decay);

  public:
    QString backend;
    Integrator();
    ~Integrator();
    // Transactional update. Failed electronic steps leave both states unchanged.
    double advance(Atoms &, Result &, int model, double dt, double gamma);
};
class Minimizer {
    std::vector<double> h;
    void reset(size_t size);

  public:
    static constexpr double tolerance = .0007;
    void clear() { h.clear(); }
    bool step(Atoms &, Result &, int model);
};
} // namespace chem
