// This test renders the *values* returned by the production density function,
// before colour mapping. Copy the raw float bits out of the Vulkan buffer.
#include "render.h"
#include "precision.h"
#include <QCoreApplication>
#include <cstdio>
#include <map>
#include <array>
#include <cmath>
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Precision surface;
    Renderer renderer;
    QFile file(":/tests/probes.csv");
    if (!file.open(QIODevice::ReadOnly))
        return 1;
    file.readLine();
    std::map<double, std::vector<std::array<double, 5>>> sets;
    while (!file.atEnd()) {
        auto row = file.readLine().trimmed().split(',');
        if (row.size() != 8)
            return 2;
        auto &v = sets[row[0].toDouble()];
        v.push_back({row[1].toDouble(), row[2].toDouble(), row[3].toDouble(), row[4].toDouble(),
                     row[5].toDouble()});
    }
    double rel = 0, max_abs = 0, delta = 0;
    int count = 0;
    for (auto &[R, rows] : sets) {
        for (int spin = 0; spin < 2; spin++) {
            std::vector<Ball> balls = {{float(R / (2 * .529177210903)), 0, 0, 1, 0, 0, 1, 0},
                                       {0, 0, 0, 1, 6, 1, 0, 0}};
            for (auto row : rows)
                balls.push_back({float(row[0]), float(row[1]), 0, 1, 0, 0, 0, 0});
            for (int mode : {5, 6}) {
                auto results = renderer.draw({int(rows.size()), 1, 0, 0, 1, 0, 0, float(mode)}, balls,
                                             &surface.field(R, spin));
                for (size_t j = 0; j < rows.size(); j++) {
                    float y;
                    std::memcpy(&y, results.constBits() + 4 * j, 4);
                    if (!std::isfinite(y))
                        return 3;
                    const double expected = rows[j][2 + spin];
                    if (mode == 5) {
                        rel = std::max(rel, std::abs(y - expected) / expected);
                        max_abs = std::max(max_abs, std::abs(y - expected));
                        ++count;
                    } else
                        delta = std::max(delta, std::abs(y - expected + rows[j][4]));
                }
            }
        }
    }
    printf("%s %d comparisons: max relative %.10g, max absolute %.10g, max change %.10g\n",
           qPrintable(renderer.name), count, rel, max_abs, delta);
    return count == 1118 && max_abs < 4.e-6 && rel < 1.2e-4 && delta < 4.e-6 ? 0 : 4;
}
