#include "workshop.h"
#include "field.h"
#include <cstring>
#include <cstdio>
#include <random>

using namespace chem;
int main() {
    Renderer gpu;
    double error = 0, texError = 0, nError = 0, sError = 0;
    int tests = 0;
    std::mt19937 rng(937);
    for (auto &preset : presets())
        for (int m : {1, 2}) {
            const auto &a = preset.atoms;
            if (a.empty())
                continue;
            auto r = evaluate(a, m);
            auto s = overlaps(a, m);
            double trace = 0;
            for (size_t i = 0; i < s.size(); ++i) {
                sError = std::max(sError, std::abs(s[i] - r.overlap.at(i)));
                trace += s[i] * r.P.at(i);
            }
            for (auto &atom : a)
                trace -= atom.valence();
            nError = std::max(nError, std::abs(trace));
            if (preset.name != "Вода" && preset.name != "Этанол")
                continue;
            for (int orbital : {-1, r.homo, r.homo + 1}) {
                auto field = fieldData(a, r, m, orbital);
                field[28] = field.size();
                std::vector<double> reference;
                for (int i = 0; i < 260; i++) {
                    V point;
                    for (int j = 0; j < 3; j++) {
                        int k = 20 + rng() % 72;
                        if (i < 120) {
                            auto &atom = a[i % a.size()];
                            k = std::clamp(int(112 * (atom.r[j] / bohr - field[16 + j]) / field[20 + j]) +
                                               int(rng() % 14) - 7,
                                           1, 110);
                        }
                        point[j] = field[16 + j] + field[20 + j] * (k + .5) / 112.;
                        field.push_back(point[j]);
                    }
                    reference.push_back(pointValue(a, r, m, orbital, point * bohr));
                }
                for (float mode : {-11.f, -12.f}) {
                    auto im = gpu.draw({int(reference.size()), 1, 0, -1, 1, 0, 0, mode}, {}, &field);
                    for (int i = 0; i < im.width(); i++) {
                        float actual;
                        memcpy(&actual, im.bits() + i * 4, sizeof(float));
                        if (!std::isfinite(actual))
                            return 2;
                        double &e = mode == -11 ? error : texError;
                        e = std::max(e, std::abs(actual - reference[i]));
                        tests++;
                    }
                }
            }
        }
    std::printf("%s · %d Vulkan probes, max |Δ| %.3g direct, %.3g texture, %.3g overlap, %.3g electrons\n",
                qPrintable(gpu.name), tests, error, texError, sError, nError);
    return error > 5e-6 || texError > 2e-5 || sError > 1e-8 || nError > 1e-7;
}
