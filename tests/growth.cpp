#include "growth.hpp"
#include <vector>
#include <stdexcept>
using namespace matter;
struct Frame {
    struct {
        double bragg, q6;
    } state;
};
void expect(bool v) {
    if (!v)
        throw std::runtime_error("Feedback controller");
}
int main() {
    Growth g;
    std::vector<Frame> trace(11, {{.49, .56}});
    trace.front().state = {0, 0};
    expect(!g.active() && g.begin(400, 3) == 2700);
    expect(g.observe(trace, 2700) == 3200 && g.stage == Growth::Holding);
    trace.assign(11, {{.5, .18}});
    expect(g.observe(trace, 3200) == 5500 && g.cycle == 2);
    trace.assign(11, {{.08, .7}});
    expect(g.observe(trace, 5500) == 7800 && g.cycle == 3);
    expect(g.observe(trace, 7800) == 7800 && !g.active() && g.stage == Growth::Limit);
    trace.assign(11, {{.6, .51}});
    expect(g.begin(7800, 2) == 10100);
    expect(g.observe(trace, 10100) == 10600 && g.active());
    expect(g.observe(trace, 10600) == 10600 && !g.active() && g.stage == Growth::Confirmed);
}
