#pragma once
#include "view.hpp"
#include "axiom_cryo.h"
#include <array>
namespace matter {
struct CellSource {
    QByteArray bytes;
    ax_plasma gas{};
    std::array<ax_transition, AX_MAX_H> photons{};
};
using Sources = std::array<CellSource, AX_CELLS>;
void recombine(CellSource &cell, uint64_t stream);
// A checkpoint can be moved without its source folder. Use a nearby
// feed only when all 64 proton and capture labels agree with it.
bool recoverSources(const QString &folder, const ax_sample &sample, Sources &out);
} // namespace matter
