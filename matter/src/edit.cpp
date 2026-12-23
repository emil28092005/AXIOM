#include "sim.hpp"
namespace ax {
void World::box(double size, u32 boundary, bool scale) {
    auto c = config;
    c.box = size;
    c.boundary = boundary;
    validate(c);
    // Reject destructive compression rather than setting a force ceiling.
    SiteState prior = *this;
    try {
        double before = potential;
        config = c;
        for (auto &p : x) {
            if (scale)
                p *= size / prior.config.box;
            require(extent(p) <= size * .5, "Wall would intersect a site");
        }
        resetForces();
        work += potential - before;
    } catch (...) {
        restore(prior);
        throw;
    }
}
void World::replace(const ax_body *sites, u32 n) {
    require(n <= (config.material == AX_HYDROGEN ? AX_MAX_H : AX_MAX_COUNT) && (sites || !n),
            "Invalid replacement sites");
    auto c = config;
    c.count = 0;
    c.layout = AX_EMPTY;
    World other(c);
    for (u32 i = 0; i < n; ++i) {
        auto &b = sites[i];
        require(finite(b.position) && extent(b.position) <= c.box * .5 && finite(b.velocity) &&
                    norm(b.velocity) <= 1.,
                "Bad position or velocity");
        other.add(b.position, b.velocity);
    }
    other.config.count = n;
    other.resetForces();
    *this = std::move(other);
}
void World::updateSites(const ax_body *sites, u32 n) {
    require(n <= count() && (sites || !n), "Invalid patch");
    if (!n)
        return;
    std::vector<bool> changed(count());
    SiteState prior = *this;
    try {
        double before = potential + kinetic();
        for (u32 j = 0; j < n; j++) {
            auto &b = sites[j];
            auto it = std::lower_bound(id.begin(), id.end(), b.id);
            require(it != id.end() && *it == b.id, "Unknown site ID");
            u32 i = u32(it - id.begin());
            require(!changed[i], "Repeated site ID");
            changed[i] = true;
            require(finite(b.velocity) && norm(b.velocity) <= 1. && finite(b.position), "Invalid site patch");
            Vec p = b.position;
            if (config.boundary == AX_PERIODIC) {
                auto wrap = [&](double v) { return std::remainder(v, config.box); };
                p = {wrap(p.x), wrap(p.y), wrap(p.z)};
            }
            require(extent(p) <= .5 * config.box, "Updated site outside box");
            x[i] = p;
            v[i] = b.velocity;
        }
        resetForces();
        work += potential + kinetic() - before;
    } catch (...) {
        restore(prior);
        throw;
    }
}
u32 World::apply(const ax_brush &b) {
    require(b.tool <= AX_ADD && finite(b.center) && extent(b.center) <= .5 * config.box + 1.e-8 &&
                finite(b.direction) && between(b.radius, .01, 2 * config.box) && between(b.amount, 0, 1.e6),
            "Invalid brush");
    SiteState prior = *this;
    try {
        double before = potential + kinetic();
        u32 n = change(b);
        config.count = count();
        if (count() != prior.x.size())
            resetForces();
        if (n)
            work += (potential + kinetic()) - before;
        else
            rng = prior.rng;
        stale = true;
        return n;
    } catch (...) {
        restore(prior);
        throw;
    }
}
u32 World::change(const ax_brush &b) {
    auto &m = mat();
    if (b.tool == AX_ADD) {
        require(b.amount >= 1 && b.amount <= 256 && b.amount == std::floor(b.amount), "Add 1 to 256 sites");
        require(count() + u32(b.amount) <= (config.material == AX_HYDROGEN ? AX_MAX_H : AX_MAX_COUNT),
                "Particle capacity reached", AX_FULL);
        const double minDist = config.material == AX_HYDROGEN ? 1.5 : m.sigma * (m.lambda > 0 ? 1.06 : 1.);
        const u32 n = count();
        double sigma = std::sqrt(kb * config.temperature / mass());
        for (u32 trial = 0; trial < 100 + 20 * u32(b.amount) && count() < n + u32(b.amount); trial++) {
            Vec off = trial ? rng.cube() * 2 : Vec{};
            if (length2(off) > 1)
                continue;
            Vec p = b.center + off * b.radius;
            if (extent(p) > .5 * config.box)
                continue;
            if (std::any_of(x.begin(), x.end(), [&](Vec q) { return length2(delta(p - q)) < sq(minDist); }))
                continue;
            add(p, rng.thermal() * sigma);
        }
        return count() - n;
    }
    if (b.tool == AX_ERASE) {
        u32 n = count(), k = 0;
        for (u32 i = 0; i < n; ++i) {
            if (length2(delta(x[i] - b.center)) > sq(b.radius)) {
                x[k] = x[i];
                v[k] = v[i];
                id[k] = id[i];
                k++;
            }
        }
        x.resize(k);
        v.resize(k);
        id.resize(k);
        return n - k;
    }
    if (!b.amount)
        return 0;
    u32 touched = 0;
    if (b.tool == AX_HEAT || b.tool == AX_COOL) {
        require(b.amount <= 2 * m.maximum, "Thermal impulse too strong");
        // Preserve the local centre-of-mass velocity whenever possible.
        // Couple to a finite local energy pulse. No changes to coordinates.
        Vec sum{};
        double weight = 0;
        for (u32 i = 0; i < count(); i++) {
            double r2 = length2(delta(x[i] - b.center)) / sq(b.radius);
            if (r2 >= 1)
                continue;
            double w = sq(1 - r2);
            ++touched;
            weight += w;
            sum += v[i] * w;
        }
        if (!touched)
            return 0;
        Vec mean = touched > 1 ? sum * (1. / weight) : Vec{};
        double k = 0;
        for (u32 i = 0; i < count(); i++) {
            double r2 = length2(delta(x[i] - b.center)) / sq(b.radius);
            if (r2 < 1)
                k += sq(1 - r2) * length2(v[i] - mean);
        }
        double t = k * mass() / (3 * kb * weight);
        double factor =
            std::sqrt(std::max(0., 1 + (b.tool == AX_HEAT ? 1 : -1) * b.amount / std::max(t, 1.e-12)));
        if (t < 1.e-12 && b.tool == AX_HEAT) {
            // A stationary group has no direction to rescale. Draw Maxwell
            // noise then remove the momentum added to the group.
            Vec added{};
            for (u32 i = 0; i < count(); i++) {
                double r2 = length2(delta(x[i] - b.center)) / sq(b.radius);
                if (r2 >= 1)
                    continue;
                Vec dv = rng.thermal() * ((1 - r2) * std::sqrt(kb * b.amount / mass()));
                v[i] += dv;
                added += dv;
            }
            if (touched > 1)
                for (u32 i = 0; i < count(); i++) {
                    double r2 = length2(delta(x[i] - b.center)) / sq(b.radius);
                    if (r2 < 1)
                        v[i] -= added * (sq(1 - r2) / weight);
                }
        } else
            for (u32 i = 0; i < count(); i++) {
                double r2 = length2(delta(x[i] - b.center)) / sq(b.radius);
                if (r2 < 1)
                    v[i] += (v[i] - mean) * ((factor - 1) * sq(1 - r2));
            }
    } else {
        require(b.amount <= .08, "Mechanical impulse too strong");
        if (b.tool == AX_PUSH)
            require(norm(b.direction) > 1.e-10, "Push needs a direction");
        for (u32 i = 0; i < count(); i++) {
            Vec d = delta(b.center - x[i]);
            double r = norm(d) / b.radius;
            if (r >= 1)
                continue;
            Vec axis = b.tool == AX_PUSH ? b.direction : d;
            if (norm(axis) < 1.e-10)
                continue;
            v[i] += axis * ((b.tool == AX_REPEL ? -1 : 1) * b.amount * sq(1 - r * r) / norm(axis));
            ++touched;
        }
    }
    for (Vec u : v)
        require(finite(u) && norm(u) <= 1., "Excessive speed", AX_UNSTABLE);
    return touched;
}
} // namespace ax
