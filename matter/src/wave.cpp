#include "wave.hpp"
namespace ax {
Wave::Wave(ax_wave_config a) : cfg(a), w(a.width), h(a.height), stride(w + 2) {
    require(w >= 16 && h >= 16 && w <= 1024 && h <= 1024 && a.sponge <= std::min(w, h) / 4,
            "Unsupported wave grid");
    require(between(a.dx_mm, 1.e-6, 1.e6) && between(a.dt_us, 1.e-9, 1.e6) &&
                between(a.density_kg_m3, 1.e-4, 1.e6) && between(a.bulk_MPa, 1.e-7, 1.e7),
            "Invalid acoustic scales");
    speed = std::sqrt(1.e6 * a.bulk_MPa / a.density_kg_m3);
    c = speed * .001 * a.dt_us / a.dx_mm;
    require(c > 0 && c * c <= .5, "Excessive wave step: c*dt/dx must be <= 1/sqrt(2)");
    const u32 n = stride * (h + 2);
    solid.assign(n, 1);
    for (auto *f : {&p, &u, &v, &keep, &right, &down})
        f->resize(n);
    for (u32 j = 0; j < h; ++j)
        for (u32 i = 0; i < w; ++i) {
            u32 k = at(i, j);
            u32 d = std::min({i, w - 1 - i, j, h - 1 - j});
            // Matched damping on pressure and velocity in a smooth rim.
            // This is a sponge, not an exactly transparent boundary.
            double r = d < a.sponge ? (a.sponge - d - .5) / a.sponge : 0.;
            keep[k] = std::exp(-.65 * c * sq(r));
        }
    reset(1);
}
void Wave::geometry() {
    for (u32 j = 0; j < h; ++j)
        for (u32 i = 0; i < w; ++i) {
            u32 k = at(i, j);
            right[k] = (solid[k] || solid[k + 1]) ? 0. : std::sqrt(keep[k] * keep[k + 1]);
            down[k] = (solid[k] || solid[k + stride]) ? 0. : std::sqrt(keep[k] * keep[k + stride]);
        }
}
void Wave::reset(int clear) {
    require(clear == 0 || clear == 1, "Invalid wave reset flag");
    steps = 0;
    for (auto *f : {&p, &u, &v})
        std::fill(f->begin(), f->end(), 0.);
    if (clear) {
        for (u32 j = 0; j < h; ++j)
            std::fill_n(solid.begin() + at(0, j), w, 0);
        geometry();
    }
}
void Wave::disk(double x, double y, double radius, int fill) {
    require(between(x, 0, w - 1) && between(y, 0, h - 1) && between(radius, .5, std::max(w, h)) &&
                (fill == 0 || fill == 1),
            "Invalid disk");
    for (u32 j = 0; j < h; ++j)
        for (u32 i = 0; i < w; ++i)
            if (sq(i - x) + sq(j - y) <= sq(radius))
                solid[at(i, j)] = uint8_t(fill);
    geometry();
    reset(0);
}
void Wave::pulse(double x, double y, double sigma, double value) {
    require(between(x, 0, w - 1) && between(y, 0, h - 1) && between(sigma, 1, std::min(w, h) / 4.) &&
                between(value, -1.e9, 1.e9),
            "Invalid pulse");
    require(!solid[at(u32(x + .5), u32(y + .5))], "Source lies in a rigid cell");
    std::vector<double> add(p.size());
    for (u32 j = 0; j < h; j++)
        for (u32 i = 0; i < w; i++) {
            u32 k = at(i, j);
            double z = (sq(i - x) + sq(j - y)) / (2 * sq(sigma));
            if (!solid[k] && z < 24) {
                add[k] = value * (1. - z) * std::exp(-z);
                p[k] += add[k];
            }
        }
    // Backward half kick for zero initial velocity at an integer time.
    for (u32 j = 0; j < h; ++j)
        for (u32 k = at(0, j); k < at(w, j); k++) {
            if (right[k])
                u[k] += .5 * c * (add[k + 1] - add[k]);
            if (down[k])
                v[k] += .5 * c * (add[k + stride] - add[k]);
        }
}
void Wave::sweep() {
    const u32 last = at(w, h - 1);
    for (u32 k = at(0, 0); k < last; ++k) {
        u[k] = right[k] * (u[k] + c * (p[k] - p[k + 1]));
        v[k] = down[k] * (v[k] + c * (p[k] - p[k + stride]));
    }
    for (u32 k = at(0, 0); k < last; ++k)
        p[k] = keep[k] * (p[k] + c * ((u[k - 1] - u[k]) + (v[k - stride] - v[k])));
    ++steps;
}
void Wave::advance(u32 n, u32 x, u32 y, double *trace, u32 capacity) {
    require(n > 0 && n <= 100000, "Invalid number of acoustic steps");
    if (trace) {
        require(x < w && y < h && !solid[at(x, y)], "Invalid receiver");
        require(capacity >= n, "Insufficient trace buffer", AX_FULL);
    }
    for (u32 t = 0; t < n; ++t) {
        sweep();
        if (trace)
            trace[t] = p[at(x, y)];
    }
}
ax_wave_stats Wave::stats() const {
    // Conserved in a rigid box: ||p^n||^2 + <q^(n-1/2),q^(n+1/2)>.
    // The energy expression excludes any future damping in a sponge.
    double e = 0;
    for (u32 j = 0; j < h; ++j)
        for (u32 k = at(0, j); k < at(w, j); k++) {
            e +=
                sq(p[k]) + u[k] * (u[k] + c * (p[k] - p[k + 1])) + v[k] * (v[k] + c * (p[k] - p[k + stride]));
        }
    return {steps, steps * cfg.dt_us, speed, c, e * sq(.001 * cfg.dx_mm) / (2.e6 * cfg.bulk_MPa)};
}
void Wave::read(double *field, uint8_t *mask, u32 size) const {
    require(field || mask, "Missing grid buffer");
    require(size >= w * h, "Insufficient grid buffer", AX_FULL);
    for (u32 j = 0; j < h; ++j) {
        if (field)
            std::copy_n(&p[at(0, j)], w, field + j * w);
        if (mask)
            std::copy_n(&solid[at(0, j)], w, mask + j * w);
    }
}
} // namespace ax
