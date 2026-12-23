#pragma once
#include "view.hpp"
#include "../studio/workshop.h"

namespace matter {
struct Cluster {
    std::vector<ax_body> sites;
    chem::Atoms atoms;
    chem::V origin;
    double mass = 0, box = 0;
    uint32_t boundary = 0;
    static Cluster expand(const Snapshot &sample, int index, int neighbors = 4);
    std::vector<ax_body> collapse(const chem::Workshop &workshop) const;
};
double waterMass(const chem::Atoms &atoms, const chem::Result &result);
} // namespace matter
