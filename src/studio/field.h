#pragma once
#include "molecule.h"

namespace chem {
// xTB uses valence electrons. Values in atomic units. Pass orbital = -1
// for the density or a zero-based MO index for a signed wave function.
std::vector<float> fieldData(const Atoms &, const Result &, int model, int orbital);
double pointValue(const Atoms &, const Result &, int model, int orbital, V pointAngstrom);
std::vector<double> overlaps(const Atoms &, int model);
} // namespace chem
