#pragma once
#include <algorithm>
namespace matter {
struct Growth {
    // All times are in path sweeps. The controller reads the two measured
    // order parameters, never particle coordinates or a reference lattice.
    enum Stage { Off, Cooling, Holding, Confirmed, Limit };
    Stage stage = Off;
    int cycle = 0, start = 0, limit = 12;
    double intensity = 0, order = 0;
    bool active() const { return stage == Cooling || stage == Holding; }
    int begin(int step, int count = 12) {
        start = step;
        limit = count;
        stage = Cooling;
        cycle = 1;
        intensity = order = 0;
        return start + 2300;
    }
    template <typename History> int observe(const History &history, int at) {
        intensity = order = 0;
        for (int i = 1; i <= 10; ++i) {
            const auto &s = history.at(history.size() - i).state;
            intensity += s.bragg * .1;
            order += s.q6 * .1;
        }
        if (std::min(intensity, order) > .35) {
            if (stage == Cooling) {
                stage = Holding;
                return at + 500;
            }
            stage = Confirmed;
            return at;
        }
        if (cycle >= limit) {
            stage = Limit;
            return at;
        }
        ++cycle;
        start = at;
        stage = Cooling;
        return at + 2300;
    }
};
} // namespace matter
