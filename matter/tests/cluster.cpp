#include "axiom_cluster.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <numeric>
#include <stdexcept>
#define TEST(t)                                                                                              \
    do {                                                                                                     \
        if (!(t))                                                                                            \
            throw std::runtime_error(#t);                                                                    \
    } while (0)
using Handle = std::unique_ptr<ax_cluster, decltype(&ax_cluster_destroy)>;
int main() {
    try {
        double d[3] = {};
        for (int i = 0; i < 3; i++)
            TEST(!ax_dimer(1u << i, &d[i]));
        TEST(std::abs(d[0] + 3.8456) < .001);
        TEST(std::abs((d[2] - d[1]) / (d[1] - d[0]) - 4) < .02);
        TEST(AX_INVALID == ax_dimer(3, &d[0]));
        double v = 0;
        TEST(!ax_para_potential(3.441, &v) && std::abs(v + 32.2117) < .0002);
        TEST(AX_INVALID == ax_para_potential(1.34, &v));
        std::printf("SG radial meshes %.10f %.10f %.10f K\n", d[2], d[1], d[0]);
        ax_config c{};
        TEST(!ax_defaults(AX_HYDROGEN, AX_CLOUD, 4, &c));
        std::unique_ptr<ax_world, decltype(&ax_destroy)> world(ax_create(&c), ax_destroy);
        TEST(world);
        ax_projector config{2, 96, 189, .0004};
        TEST(!ax_cluster_create(&config, world.get()));
        ax_body points[4]{};
        for (int j = 0; j < 4; j++)
            points[j].position = {j < 2 ? -1.84 : 1.84, (j % 2 ? 1 : -1) * .3707, 0};
        TEST(!ax_replace(world.get(), points, 4));
        Handle a(ax_cluster_create(&config, world.get()), ax_cluster_destroy);
        Handle b(ax_cluster_create(&config, nullptr), ax_cluster_destroy);
        TEST(a && b);
        world.reset();
        ax_estimate e{}, ref{};
        std::array<ax_pose, 96> poses{};
        TEST(AX_IDLE == ax_cluster_poses(a.get(), poses.data(), 96));
        TEST(AX_INVALID == ax_cluster_run(a.get(), 2048));
        TEST(!ax_cluster_run(a.get(), 24));
        TEST(!ax_cluster_run(b.get(), 11) && !ax_cluster_run(b.get(), 13));
        TEST(!ax_cluster_observe(a.get(), &e) && !ax_cluster_observe(b.get(), &ref));
        TEST(e.blocks == 24 && e.measured == 18 && e.measured + e.warmup == e.blocks);
        TEST(e.proton[0] == 1 && e.proton[1] == 2 && e.proton[2] == 3 && e.proton[3] == 4 &&
             ref.proton[0] == 0);
        TEST(e.mean_K == ref.mean_K && e.mean_distance == ref.mean_distance && e.sem_K == ref.sem_K);
        TEST(e.accepted > .99 && std::abs(e.mean_K - d[0]) < .00005);
        TEST(std::abs(e.mean_distance - 5.03689) < .30);
        TEST(AX_FULL == ax_cluster_poses(a.get(), poses.data(), 93));
        TEST(!ax_cluster_poses(a.get(), poses.data(), 96));
        for (auto &q : poses) {
            auto u = q.centre[0], v = q.centre[1];
            TEST(std::hypot(u.x + v.x, u.y + v.y, u.z + v.z) < 1.e-10);
        }
        std::array<double, AX_DISTANCE_BINS> hist{};
        TEST(AX_FULL == ax_cluster_distances(a.get(), hist.data(), 84));
        TEST(!ax_cluster_distances(a.get(), hist.data(), hist.size()));
        TEST(std::abs(std::accumulate(hist.begin(), hist.end(), 0.) - 1) < 1.e-11);
        TEST(std::all_of(hist.begin(), hist.end(), [](double x) { return x >= 0; }));
        std::printf("DMC %.8f K distance %.6f A acceptance %.6g\n", e.mean_K, e.mean_distance, e.accepted);
    } catch (const std::exception &e) {
        std::fprintf(stderr, "%s: %s\n", e.what(), ax_error());
        return 1;
    }
}
