#pragma once
#include "record.hpp"

namespace layers {
struct Detector {
    // All indices refer to the current box, not a crystallographic basis.
    static constexpr int fixed = 5;
    std::array<Index, fixed + 1> lines{
        {{4, 2, 0}, {0, 0, 0}, {0, 4, 0}, {4, -2, 0}, {2, 2, 0}}};
    struct Reading {
        double centre = 0, average = 0, spread = 0;
    };
    using Strip = std::array<Reading, 13>;
    std::array<Strip, fixed + 1> strips{};
    int peakColumn = 0;
    double maxError = 0;
    int row = 0, column = 6;
    bool native = false;
    Index direction(int r, int i) const {
        auto wave = lines.at(r);
        wave[2] = i - 6;
        return wave;
    }
    Index direction() const { return direction(row, column); }
    const Reading &chosen() const { return strips.at(row).at(column); }
    void select(int r) {
        row = r;
        column = 0;
        for (int i = 1; i < 13; i++)
            if ((r != 1 || i != 6) && strips[r][i].average > chosen().average)
                column = i;
        if (row == fixed)
            column = peakColumn;
    }
    explicit Detector(const Chain &q, bool required = false);
    void write(std::ostream &out, bool adaptive = false) const;
};
int scanFile(const fs::path &file, bool adaptive = false);
} // namespace layers
