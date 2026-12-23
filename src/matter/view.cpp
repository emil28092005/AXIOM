#include "view.hpp"
#include <cmath>
#include <numeric>
#include <algorithm>
#include <unordered_map>
#include <limits>
#include <QLineF>

namespace matter {
void Snapshot::read(ax_world *w) {
    check(ax_configuration(w, &c));
    check(ax_properties_of(c.material, &m));
    check(ax_observe(w, &s));
    bodies.resize(s.count);
    check(ax_read(w, bodies.data(), s.count));
    pairs.clear();
    if (c.material == AX_HYDROGEN) {
        uint32_t n = 0;
        check(ax_pairs(w, nullptr, 0, &n));
        pairs.resize(n);
        check(ax_pairs(w, pairs.data(), n, &n));
    }
}
void Lens::set(QSize size, const Snapshot &data) {
    rotation = QQuaternion::fromEulerAngles(pitch, yaw, 0.f);
    float edge = std::min(size.width(), size.height());
    scale = .675f * edge * zoom / data.c.box;
    extent = scale * data.c.box;
    origin = QPointF(size.width() * .5, size.height() * .5) + pan * edge;
}
QVector3D Lens::project(QVector3D p) const {
    auto a = rotation.rotatedVector(p - center) * scale;
    return {float(origin.x() + a.x()), float(origin.y() - a.y()), a.z()};
}
QVector3D Lens::unproject(QPointF p, float z) const {
    auto d = p - origin;
    return rotation.conjugated().rotatedVector(QVector3D(d.x(), -d.y(), z) / scale) + center;
}
float Lens::projectedRadius(const Snapshot &data) const {
    float ratio = mode == Contacts ? .278f : .439f;
    if (data.c.material == AX_HYDROGEN)
        ratio = mode == Contacts ? .337f : .405f;
    return std::max(.65f, float(scale * data.m.spacing * ratio * radii));
}
int Lens::pick(const Snapshot &data, QPointF p, float slop) const {
    float r = projectedRadius(data) + slop, best = -1.e9f;
    int id = -1;
    for (auto &b : data.bodies) {
        auto q = project(vec(b.position));
        if (cut < .999f && q.z() > extent * cut)
            continue;
        float dx = q.x() - p.x(), dy = q.y() - p.y();
        float k = r * r - dx * dx - dy * dy;
        if (k < 0)
            continue;
        float z = q.z() + std::sqrt(k);
        if (z > best) {
            id = int(b.id);
            best = z;
        }
    }
    return id;
}
void Lens::fit(const Snapshot &data, float fraction) {
    QVector3D sum;
    int count = 0;
    for (auto &b : data.bodies)
        if (b.dense || !data.s.dense) {
            sum += vec(b.position);
            ++count;
        }
    center = count ? sum / float(count) : QVector3D{};
    pan = {};
    zoom = 1;
    if (!count)
        return;
    std::vector<float> radii;
    for (auto &b : data.bodies)
        if (b.dense || !data.s.dense)
            radii.push_back((vec(b.position) - center).length());
    std::sort(radii.begin(), radii.end());
    float r = radii[size_t((count - 1) * (count > 80 ? .965 : 1.))] + float(data.m.spacing) * .55f;
    zoom = std::clamp(float(fraction * data.c.box / (1.35 * r)), .5f, 10.f);
}
namespace {
QVector3D mix(QVector3D a, QVector3D b, float v) {
    return a + (b - a) * std::clamp(v, 0.f, 1.f);
}
QVector3D color(const ax_body &b, const Snapshot &d, int type) {
    if (type == Molecule) {
        return std::array<QVector3D, 4>{{{.16, .85, .77}, {1., .62, .26}, {.42, .61, 1.}, {.79, .58, 1.}}}.at(
            b.id % 4);
    }
    if (type == Order) {
        if (b.ordered)
            return {1, .694f, .305f};
        if (b.dense)
            return {.245f, .875f, .768f};
        return {.38f, .56f, .90f};
    }
    if (type == Speed) {
        float v =
            vec(b.velocity).length() *
            std::sqrt(103.64269653 * d.c.mass / (3 * 8.617333262145e-5 * std::max(5., d.s.temperature)));
        if (v < 1)
            return mix({.23f, .33f, .98f}, {.19f, .91f, .89f}, v);
        return mix({.19f, .91f, .89f}, {1, .35f, .13f}, (v - 1) * 1.1f);
    }
    float t = std::min(1.f, b.neighbors / (d.c.material == AX_ARGON ? 12.f : 4.f));
    switch (d.c.material) {
    case AX_HYDROGEN:
        return b.dense ? QVector3D(.78f, .98f, .95f) : QVector3D(.89f, .92f, 1);
    case AX_WATER:
        return mix({.25f, .53f, .95f}, {.22f, .83f, 1.f}, t);
    case AX_SILICON:
        return mix({.88f, .49f, .31f}, {1.f, .72f, .42f}, t);
    default:
        return mix({.40f, .51f, .98f}, {.33f, .795f, .98f}, t);
    }
}
constexpr int Tile = 24, Header = 32;
} // namespace
void View::assemble(QSize size, const Lens &l, const Snapshot &d) {
    primitives.clear();
    auto r = l.projectedRadius(d);
    float a = l.scale * d.m.spacing;
    float W = size.width(), H = size.height();
    float span = std::max(a * 4, std::max(W, H));
    QVector3D low(1.e20f, 1.e20f, 1.e20f), high = -low;
    std::vector<QVector3D> pos(d.bodies.size());
    std::vector<bool> active(pos.size());
    for (size_t i = 0; i < pos.size(); i++) {
        const auto &b = d.bodies[i];
        QVector3D p = l.project(vec(b.position));
        pos[i] = p;
        if (l.cut < .999f && p.z() > l.extent * l.cut)
            continue;
        if (p.x() < -3 * a || p.y() < -3 * a || p.x() > W + 3 * a || p.y() > H + 3 * a)
            continue;
        active[i] = true;
        auto rgb = color(b, d, l.color);
        primitives.push_back(
            {p.x(), p.y(), p.z(), r, rgb.x(), rgb.y(), rgb.z(), b.dense ? float(b.id) : -float(b.id)});
        for (int k = 0; k < 3; k++) {
            low[k] = std::min(low[k], p[k]);
            high[k] = std::max(high[k], p[k]);
        }
    }
    if (primitives.empty()) {
        low = high = {W / 2, H / 2, 0};
    }
    auto mid = (low + high) * .5f;
    auto bounds = high - low;
    span = std::max({bounds.x(), bounds.y(), bounds.z()}) + a * 4.6f;
    float fog = std::max(1.f, bounds.z() + a * 1.5f);
    auto link = [&](size_t i, size_t j, bool bond) {
        if (!active[i] || !active[j] || primitives.size() >= Renderer::primitiveCapacity)
            return;
        auto x = pos[i], y = pos[j];
        if ((x - y).length() > a * 1.75f)
            return;
        primitives.push_back({x.x(), x.y(), x.z(), -std::max(.98f, r * (bond ? .31f : .20f)), y.x(), y.y(),
                              y.z(), bond ? 1.f : 0.f});
    };
    if (d.c.material == AX_HYDROGEN && l.mode != Surface) {
        for (auto &pair : d.pairs)
            if (pair.bound) {
                size_t i = 0, j = 0;
                while (i < pos.size() && d.bodies[i].id != pair.first)
                    ++i;
                while (j < pos.size() && d.bodies[j].id != pair.second)
                    ++j;
                if (i < pos.size() && j < pos.size())
                    link(i, j, true);
            }
    } else if (l.mode == Contacts) {
        // Spatial bins in screen space, followed by a true 3D distance test.
        float range = l.scale * d.m.sigma * (d.c.material == AX_ARGON ? 1.425f : 1.38f);
        auto key = [](int x, int y) { return (int64_t(x) + 32768) * 1048576LL + y; };
        std::unordered_map<int64_t, std::vector<size_t>> bins;
        for (size_t i = 0; i < pos.size(); i++)
            if (active[i]) {
                int x = int(std::floor(pos[i].x() / range)), y = int(std::floor(pos[i].y() / range));
                for (int j = x - 1; j <= x + 1; j++)
                    for (int k = y - 1; k <= y + 1; k++) {
                        auto it = bins.find(key(j, k));
                        if (it == bins.end())
                            continue;
                        for (size_t v : it->second)
                            if ((pos[i] - pos[v]).lengthSquared() < range * range)
                                link(i, v, false);
                    }
                bins[key(x, y)].push_back(i);
            }
    }
    int nx = (size.width() + Tile - 1) / Tile, ny = (size.height() + Tile - 1) / Tile, tiles = nx * ny;
    grid.assign(Header + tiles + 1, 0.f);
    grid[0] = nx;
    grid[1] = ny;
    grid[2] = Tile;
    grid[3] = d.c.material;
    grid[4] = mid.x();
    grid[5] = mid.y();
    grid[6] = mid.z();
    grid[7] = span;
    grid[8] = a;
    grid[9] = fog;
    grid[10] = r;
    grid[11] = l.extent;
    grid[12] = l.origin.x();
    grid[13] = l.origin.y();
    grid[14] = l.chamber ? 1.f : 0.f;
    grid[15] = d.c.material == AX_ARGON ? 1.34f : (d.c.material == AX_HYDROGEN ? .6f : 1.02f);
    grid[16] = d.c.material == AX_HYDROGEN ? 1.18f : 1.68f;
    grid[17] = gpu.software ? 1.f : 0.f;
    grid[18] = l.color;
    grid[19] = active.size();
    grid[21] = l.mode == Probability ? 1.f : 0.f;
    std::vector<unsigned> offsets(tiles + 1);
    auto bins = [&](float margin, auto insert) {
        for (int i = 0; i < int(primitives.size()); ++i) {
            auto &b = primitives[i];
            bool line = b.r < 0;
            float rad = line ? 1.f - b.r : std::max(b.r + 2.f, a * margin);
            float x = line ? b.red : b.x, y = line ? b.green : b.y;
            int x0 = std::max(0, int(std::floor((std::min(b.x, x) - rad) / Tile)));
            int x1 = std::min(nx - 1, int((std::max(b.x, x) + rad) / Tile));
            int y0 = std::max(0, int(std::floor((std::min(b.y, y) - rad) / Tile)));
            int y1 = std::min(ny - 1, int((std::max(b.y, y) + rad) / Tile));
            for (int yy = y0; yy <= y1; ++yy)
                for (int xx = x0; xx <= x1; ++xx)
                    insert(xx + yy * nx, i);
        }
    };
    float margin = l.mode == Surface ? grid[16] : 1.39f;
    for (;;) {
        std::fill(offsets.begin(), offsets.end(), 0);
        bins(margin, [&](int k, int) { offsets[k + 1]++; });
        std::partial_sum(offsets.begin(), offsets.end(), offsets.begin());
        if (offsets.back() + grid.size() <= Renderer::gridCapacity)
            break;
        if (margin < .01f)
            throw std::runtime_error("Tile budget exceeded");
        margin = margin > .75f ? .74f : 0;
    }
    for (int k = 0; k <= tiles; k++) {
        offsets[k] += unsigned(grid.size());
        grid[Header + k] = float(offsets[k]);
    }
    grid.resize(offsets.back());
    bins(margin, [&](int k, int i) { grid[offsets[k]++] = float(i); });
}
QImage View::draw(QSize size, Lens lens, const Snapshot &snap) {
    lens.set(size, snap);
    assemble(size, lens, snap);
    Camera c{size.width(),
             size.height(),
             int(primitives.size()),
             lens.selected,
             lens.scale,
             lens.yaw,
             lens.pitch,
             float(lens.mode == Probability ? 0 : lens.mode)};
    return gpu.draw(c, primitives, &grid).copy();
}
} // namespace matter
