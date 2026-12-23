#include "sim.hpp"
namespace ax {
const ax_properties &properties(u32 type) {
    // mass sigma epsilon lambda cutoff nearest-neighbor timestep typicalT UIlimit
    // "room" denotes a convenient reference temperature for each model.
    static constexpr ax_properties materials[] = {
        {39.948, 3.405, 119.8 * kb, 0, 3 * 3.405, 1.093 * 3.405, 8, 90, 480},
        {15.99491461957 + 2 * 1.00782503223, 2.3925, 6.189 * 4184 / 96485.33212331, 23.15, 1.8 * 2.3925,
         2.761, 4, 300, 1200},
        {28.085, 2.0951, 2.1683, 21, 1.8 * 2.0951, 2.35167, 1, 300, 5000},
        {1.00782503223, 1., 4.73214, 0, 5.25, .7414, .04, 300, 12000}};
    require(type < std::size(materials), "Unknown material");
    return materials[type];
}
ax_config defaults(u32 type, u32 layout, u32 n) {
    auto &m = properties(type);
    require(layout <= AX_EMPTY && n <= AX_MAX_COUNT, "Invalid layout or count");
    if (type == AX_HYDROGEN) {
        require((layout == AX_EMPTY || layout == AX_CLOUD) && n <= AX_MAX_H,
                "Use a cloud of up to 8 H atoms");
        return {
            type, AX_WALLS, layout, layout == AX_EMPTY ? 0 : n, 1753, std::max(5.5, 3.35 * std::cbrt(n)), 450,
            7.,   m.step,   m.mass};
    }
    require(layout != AX_DROPS || n >= 2, "Two clusters need at least two sites");
    bool ar = type == AX_ARGON;
    double cell = m.spacing * (ar ? std::sqrt(2.) : 4 / std::sqrt(3.));
    u32 base = ar ? 4 : 8;
    double blocks = std::cbrt(double(n) / base);
    double L = std::max(7., 2.7 * std::cbrt(n) + .75) * m.sigma;
    double t = m.room;
    if (layout == AX_CRYSTAL || layout == AX_DROPS) {
        L = std::max(7 * m.sigma, (layout == AX_CRYSTAL ? 1.8 : 2.55) * cell * blocks + 1.5 * m.sigma);
        if (layout == AX_CRYSTAL)
            t = ar ? 28 : (type == AX_WATER ? 160 : 300);
    } else if (layout == AX_BULK) {
        auto k = u32(std::round(blocks));
        require(k >= (ar ? 4u : 2u) && k * k * k * base == n,
                ar ? "FCC bulk needs 4k^3 sites, k >= 4" : "Diamond bulk needs 8k^3 sites, k >= 2");
        L = k * cell;
        t = ar ? 30 : (type == AX_WATER ? 180 : 300);
    } else if (layout == AX_CLOUD) {
        L = std::max(m.sigma * 6.6, std::cbrt(n / (ar ? .105 : .055)) * m.sigma);
        t = ar ? 215 : (type == AX_WATER ? 750 : 3500);
    }
    return {type,   layout == AX_BULK ? u32(AX_PERIODIC) : u32(AX_WALLS),
            layout, layout == AX_EMPTY ? 0 : n,
            1753,   L,
            t,      m.step * 65,
            m.step, m.mass};
}
void validate(const ax_config &c) {
    auto &m = properties(c.material);
    if (c.material == AX_HYDROGEN)
        require(c.count <= AX_MAX_H && (c.layout == AX_CLOUD || c.layout == AX_EMPTY),
                "Invalid H model configuration");
    require(c.boundary <= AX_PERIODIC && c.layout <= AX_EMPTY && c.count <= AX_MAX_COUNT,
            "Unsupported boundary, layout or count");
    require(between(c.box, c.boundary == AX_PERIODIC ? 2 * m.cutoff : 2 * m.sigma, 10000),
            "Box length outside range, periodic boxes need two cutoffs");
    require(between(c.temperature, 0, m.maximum) && (c.tau == 0 || between(c.tau, c.step, 1.e9)),
            "Invalid thermal bath");
    require(between(c.step, .01, m.step * 1.25) && between(c.mass, m.mass * .75, m.mass * 2),
            "Invalid time step or mass");
}
} // namespace ax
