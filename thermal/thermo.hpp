#pragma once
#include "record.hpp"

namespace calor {
using namespace layers;

// Register sites ONCE. These labels only measure displacements. They do
// not participate in proposals, energies, acceptance, or structure labels.
struct Registry {
    Sites fixed{};
    bool valid = false;
    double initialError = 0;
    Registry() = default;
    Registry(Vec box, const Sites &c) {
        const auto layers = analyze(box, c);
        if (layers.hex + layers.cubic != planes)
            return;
        const auto model = reference(box, layers.pattern);
        int anchor = 0;
        while (anchor < count && layers.assignment[anchor] != 0)
            ++anchor;
        if (anchor == count)
            return;
        Vec origin = c[anchor] - model[0];
        auto nearest = [&](Vec r) {
            double best = 1.e20;
            int id = -1;
            for (int j = 0; j < count; ++j) {
                double d = length2(image(r - origin - model[j], box));
                if (d < best) {
                    best = d;
                    id = j;
                }
            }
            return id;
        };
        for (int cycle = 0; cycle < 3; ++cycle) {
            Vec mean{};
            for (auto v : c)
                mean += image(v - origin - model[nearest(v)], box);
            origin += mean * (1. / count);
        }
        std::bitset<count> used;
        for (int i = 0; i < count; ++i) {
            int j = nearest(c[i]);
            used.set(j);
            fixed[i] = image(origin + model[j], box);
            initialError = std::max(initialError, norm(image(c[i] - fixed[i], box)));
        }
        valid = used.all() && initialError < box.x / 8;
    }
    // Remove one common translation, never individual site exchanges.
    // The molecular centroids can cross periodic faces independently.
    struct Distance {
        double squared = 0, maximum = 0;
        int outside = 0;
    };
    Distance measure(Vec box, const Sites &c) const {
        require(valid, "Cannot measure a missing site registry");
        Vec translation{};
        for (int d = 0; d < 3; ++d) {
            Complex phase{};
            for (int i = 0; i < count; ++i) {
                Vec f = parts(c[i] - fixed[i], box);
                phase += turn(d == 0 ? f.x : (d == 1 ? f.y : f.z));
            }
            const double a = std::arg(phase) / (2 * pi);
            if (d == 0)
                translation.x = a * box.x;
            if (d == 1)
                translation.y = a * box.y;
            if (d == 2)
                translation.z = a * box.z;
        }
        Vec mean{};
        for (int i = 0; i < count; ++i)
            mean += image(c[i] - fixed[i] - translation, box);
        translation += mean * (1. / count);
        Distance r;
        for (int i = 0; i < count; ++i) {
            double d2 = length2(image(c[i] - fixed[i] - translation, box));
            r.squared += d2 / count;
            r.maximum = std::max(r.maximum, std::sqrt(d2));
            r.outside += d2 >= sq(box.x / 8);
        }
        return r;
    }
};

// Thermodynamic derivative of the primitive path action at fixed volume,
// independent of the gradients used in the centroid-virial estimator.
inline double thermodynamic(const Chain &q) {
    double sum = 0.;
    const int P = q.beads();
    for (int j = 0; j < P; ++j)
        for (int i = 0; i < count; ++i)
            sum += length2(q.positions[j][i] - q.positions[(j + 1) % P][i]);
    return 1.5 * P * q.T - P * sq(q.T) * sum / (4. * lambda * count);
}

// Change the box by moving centroids. Scale internal fluctuations by
// the free-path width when coarsening a cold chain. When starting from a
// disordered run with fewer slices, start from coincident copies instead.
inline Chain prepare(const Chain &source, double t, double density, int P, u64 seed) {
    require(between(density, .020, .028) && between(t, 4., 30.) && seed > 0,
            "Expected 4..30 K, 0.020..0.028 molecules/A^3 and a positive seed");
    require(P >= 16 && std::has_single_bit(unsigned(P)) && P <= Chain::limit, "Invalid grid");
    const auto L = dimensions(density);
    auto c = source.centres();
    Sites target{};
    const double scale = std::cbrt(source.box.density / density);
    require(norm(source.box.L * scale - L) < 1.e-7, "Wrong box shape");
    for (int i = 0; i < count; ++i)
        target[i] = image(c[i] * scale, L);
    Chain q(Cell(L), target, P, t, seed);
    if (source.beads() >= P) {
        const double ratio = std::sqrt(source.T / t);
        for (int b = 0; b < P; ++b)
            for (int i = 0; i < count; ++i) {
                Vec r = source.positions[b * source.beads() / P][i];
                q.positions[b][i] += (r - c[i]) * ratio;
            }
        q.reset();
    }
    return q;
}

struct Radial {
    // All separations below this limit have unique nearest images.
    static constexpr int bins = 128;
    static constexpr double width = .05;
    static constexpr int probes = 16;
    std::array<u64, bins> histogram{};
    u64 frames = 0;
    void sample(const Chain &q) {
        int step = q.beads() / probes;
        require(step > 0 && q.beads() % probes == 0, "Invalid radial grid");
        const auto L = q.box.L;
        require(std::min({L.x, L.y, L.z}) >= 2 * bins * width, "Cell too small for radial profile");
        for (int b = int(frames % step); b < q.beads(); b += step) {
            const auto &r = q.positions[b];
            for (int i = 1; i < count; ++i)
                for (int j = 0; j < i; ++j) {
                    double d = norm(image(r[i] - r[j], L));
                    const int k = int(d / width);
                    if (k < bins)
                        ++histogram[k];
                }
        }
        ++frames;
    }
    std::string csv(const Chain &q) const {
        require(frames > 0, "No radial data");
        const double V = volume(q.box.L);
        std::ostringstream s;
        s << std::setprecision(17) << "r_A,count,uniform_expected,g\n";
        for (int i = 0; i < bins; ++i) {
            double r = i * width;
            double shell = (4 * pi / 3) * (std::pow(r + width, 3) - std::pow(r, 3));
            double expected = frames * double(probes) * (count * (count - 1) / 2) * shell / V;
            s << r + width / 2 << ',' << histogram[i] << ',' << expected << ',' << histogram[i] / expected
              << '\n';
        }
        return s.str();
    }
};
} // namespace calor
