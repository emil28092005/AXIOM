#include "motion.hpp"
struct ax_motion : ax::Motion {
    using ax::Motion::Motion;
    explicit ax_motion(ax::Motion state) : Motion(std::move(state)) {}
};
#include "wave.hpp"
struct ax_wave : ax::Wave {
    using ax::Wave::Wave;
};
struct ax_cryo : ax::Cryo {
    using ax::Cryo::Cryo;
    explicit ax_cryo(ax::Cryo value) : Cryo(std::move(value)) {}
};
struct ax_cluster : ax::Projector {
    using ax::Projector::Projector;
};
#include <cstring>
#include <memory>
struct ax_world : ax::World {
    using ax::World::World;
};
namespace {
thread_local char failure[256] = {};
void error(const char *msg) noexcept {
    size_t n = std::min(sizeof(failure) - 1, std::strlen(msg));
    std::memcpy(failure, msg, n);
    failure[n] = 0;
}
template <class F> int protect(F f) noexcept {
    failure[0] = 0;
    try {
        f();
        return AX_OK;
    } catch (const ax::Fault &e) {
        error(e.what());
        return e.code;
    } catch (const std::exception &e) {
        error(e.what());
        return AX_ERROR;
    } catch (...) {
        error("Unknown failure");
        return AX_ERROR;
    }
}
template <class T> T &ptr(T *p) {
    ax::require(p, "Null pointer");
    return *p;
}
} // namespace
extern "C" {
ax_wave *ax_wave_create(const ax_wave_config *cfg) {
    ax_wave *q = nullptr;
    protect([&] { q = new ax_wave(ptr(cfg)); });
    return q;
}
void ax_wave_destroy(ax_wave *q) {
    delete q;
}
int ax_wave_observe(const ax_wave *q, ax_wave_stats *s) {
    return protect([&] { ptr(s) = ptr(q).stats(); });
}
int ax_wave_reset(ax_wave *q, int clear) {
    return protect([&] { ptr(q).reset(clear); });
}
int ax_wave_disk(ax_wave *q, double x, double y, double radius, int fill) {
    return protect([&] { ptr(q).disk(x, y, radius, fill); });
}
int ax_wave_pulse(ax_wave *q, double x, double y, double sigma, double value) {
    return protect([&] { ptr(q).pulse(x, y, sigma, value); });
}
int ax_wave_advance(ax_wave *q, uint32_t n, uint32_t x, uint32_t y, double *trace, uint32_t capacity) {
    return protect([&] { ptr(q).advance(n, x, y, trace, capacity); });
}
int ax_wave_read(const ax_wave *q, double *p, uint8_t *mask, uint32_t cap) {
    return protect([&] { ptr(q).read(p, mask, cap); });
}
ax_motion *ax_motion_join(const ax_world *const *cells, const ax_plasma *gas, double gap) {
    ax_motion *q = nullptr;
    protect([&] {
        ax::require(cells, "Missing source cells");
        std::array<const ax::World *, AX_CELLS> sources{};
        for (int i = 0; i < AX_CELLS; ++i)
            sources[i] = cells[i];
        q = new ax_motion(sources, gas, gap);
    });
    return q;
}
ax_motion *ax_motion_launch(const ax_cryo *sample, double temperature, uint64_t seed) {
    ax_motion *q = nullptr;
    protect([&] { q = new ax_motion(ptr(sample).sample(), temperature, seed); });
    return q;
}
size_t ax_motion_save_size(const ax_motion *q) {
    return q ? ax::Motion::saveSize() : 0;
}
int ax_motion_save(const ax_motion *q, void *out, size_t cap) {
    return protect([&] {
        ax::require(out && cap >= ax::Motion::saveSize(), "Missing or small motion buffer");
        auto bytes = ptr(q).save();
        std::memcpy(out, bytes.data(), bytes.size());
    });
}
ax_motion *ax_motion_load(const void *data, size_t length) {
    ax_motion *q = nullptr;
    protect([&] {
        ax::require(data && length == ax::Motion::saveSize(), "Bad motion input", AX_BAD_SAVE);
        q = new ax_motion(ax::Motion::load({static_cast<const uint8_t *>(data), length}));
    });
    return q;
}
void ax_motion_destroy(ax_motion *q) {
    delete q;
}
int ax_motion_read(const ax_motion *q, ax_motion_frame *out) {
    return protect([&] { ptr(out) = ptr(q).read(); });
}
int ax_motion_run(ax_motion *q, uint32_t steps, double dt, double temperature, double tau) {
    return protect([&] { ptr(q).run(steps, dt, temperature, tau); });
}
int ax_motion_box(ax_motion *q, double length) {
    return protect([&] { ptr(q).resize(length); });
}
int ax_motion_kick(ax_motion *q, uint32_t id, ax_vec delta) {
    return protect([&] { ptr(q).kick(id, delta); });
}
ax_cryo *ax_motion_project(const ax_motion *q, uint32_t beads, double temperature, uint64_t seed) {
    ax_cryo *result = nullptr;
    protect([&] { result = new ax_cryo(ptr(q).project(beads, temperature, seed)); });
    return result;
}
ax_cryo *ax_cryo_create(const ax_cryo_config *cfg, const ax_world *const *cells, const ax_plasma *gas) {
    ax_cryo *q = nullptr;
    protect([&] {
        ax::require(cells || !gas, "Provide the source cells with the plasma inventories");
        auto fresh = std::make_unique<ax_cryo>(ptr(cfg));
        if (cells)
            for (int i = 0; i < AX_CELLS; i++) {
                for (int j = 0; j < i; ++j)
                    ax::require(cells[i] != cells[j], "A cell cannot supply two batches");
                fresh->supply(i, ptr(cells[i]), gas ? &gas[i] : nullptr);
            }
        q = fresh.release();
    });
    return q;
}
void ax_cryo_destroy(ax_cryo *q) {
    delete q;
}
int ax_cryo_configuration(const ax_cryo *q, ax_cryo_config *cfg) {
    return protect([&] { ptr(cfg) = ptr(q).config(); });
}
size_t ax_cryo_save_size(const ax_cryo *q) {
    if (!q) {
        error("No quantum sample");
        return 0;
    }
    return q->saveSize();
}
int ax_cryo_save(const ax_cryo *q, void *out, size_t capacity) {
    return protect([&] {
        auto &src = ptr(q);
        ax::require(out, "Null output buffer");
        ax::require(capacity >= src.saveSize(), "Path buffer too small", AX_FULL);
        auto bytes = src.save();
        std::memcpy(out, bytes.data(), bytes.size());
    });
}
ax_cryo *ax_cryo_load(const void *data, size_t length) {
    ax_cryo *q = nullptr;
    protect([&] {
        ax::require(data && length >= 604 && length <= 604 + 768 * AX_MAX_BEADS, "Invalid path storage size",
                    AX_BAD_SAVE);
        q = new ax_cryo(ax::Cryo::load({static_cast<const uint8_t *>(data), length}));
    });
    return q;
}
int ax_cryo_bath(ax_cryo *q, double temperature) {
    return protect([&] { ptr(q).bath(temperature); });
}
int ax_cryo_run(ax_cryo *q, uint32_t sweeps) {
    return protect([&] { ptr(q).run(sweeps); });
}
int ax_cryo_isobaric(ax_cryo *q, uint32_t sweeps, double MPa, double width, ax_volume_stats *stats) {
    return protect([&] {
        auto &out = ptr(stats);
        out = ptr(q).isobaric(sweeps, MPa, width);
    });
}
int ax_cryo_reseed(ax_cryo *q, uint64_t stream) {
    return protect([&] { ptr(q).reseed(stream); });
}
int ax_cryo_refine(ax_cryo *q) {
    return protect([&] { ptr(q).refine(); });
}
int ax_cryo_read(const ax_cryo *q, ax_vec *out, uint32_t capacity) {
    return protect([&] { ptr(q).read(out, capacity); });
}
int ax_cryo_scatter(const ax_cryo *q, const ax_vec *wave, double *out, uint32_t count) {
    return protect([&] { ptr(q).scatter(wave, out, count); });
}
int ax_cryo_observe(const ax_cryo *q, ax_sample *out) {
    return protect([&] { ptr(out) = ptr(q).sample(); });
}
int ax_dimer(uint32_t stride, double *energy_K) {
    return protect([&] { ptr(energy_K) = ax::dimer(stride); });
}
int ax_para_potential(double r, double *value_K) {
    return protect([&] { ptr(value_K) = ax::potentialSG(r); });
}
ax_cluster *ax_cluster_create(const ax_projector *config, const ax_world *source) {
    ax_cluster *q = nullptr;
    protect([&] { q = new ax_cluster(ptr(config), source); });
    return q;
}
void ax_cluster_destroy(ax_cluster *q) {
    delete q;
}
int ax_cluster_run(ax_cluster *q, uint32_t blocks) {
    return protect([&] { ptr(q).run(blocks); });
}
int ax_cluster_observe(const ax_cluster *q, ax_estimate *out) {
    return protect([&] { ptr(out) = ptr(q).summary; });
}
int ax_cluster_poses(const ax_cluster *q, ax_pose *out, uint32_t capacity) {
    return protect([&] { ptr(q).poses(out, capacity); });
}
int ax_cluster_distances(const ax_cluster *q, double *out, uint32_t capacity) {
    return protect([&] { ptr(q).distances(out, capacity); });
}
int ax_plasma_begin(ax_plasma *gas, uint32_t nuclei, uint64_t seed) {
    return protect([&] {
        ax_plasma g{};
        g.total = nuclei;
        g.random = seed;
        ax::inventory(g);
        ptr(gas) = g;
    });
}
int ax_plasma_rates(const ax_plasma *gas, const ax_radiation *light, ax_rates *out) {
    return protect([&] { ptr(out) = ax::rates(ptr(gas), ptr(light)); });
}
int ax_plasma_event(ax_plasma *gas, const ax_radiation *light, ax_transition *out) {
    return protect([&] {
        auto g = ptr(gas);
        auto t = ax::transition(g, ptr(light));
        ptr(out) = t;
        *gas = g;
    });
}
ax_world *ax_confine(const ax_plasma *gas, const ax_config *cell) {
    ax_world *w = nullptr;
    protect([&] {
        auto &g = ptr(gas);
        ax::inventory(g);
        auto &c = ptr(cell);
        ax::require(g.total == g.atoms, "All nuclei must be neutral before confinement");
        ax::require(c.material == AX_HYDROGEN && c.layout == AX_CLOUD && c.count == g.total &&
                        c.mass == ax::properties(AX_HYDROGEN).mass,
                    "Confinement requires a matching 1H cloud");
        w = new ax_world(c);
    });
    return w;
}
uint32_t ax_version(void) {
    return AX_ABI;
}
const char *ax_error(void) {
    return failure;
}
int ax_properties_of(uint32_t material, ax_properties *out) {
    return protect([&] { ptr(out) = ax::properties(material); });
}
int ax_defaults(uint32_t material, uint32_t layout, uint32_t count, ax_config *out) {
    return protect([&] {
        auto c = ax::defaults(material, layout, count);
        ax::validate(c);
        ptr(out) = c;
    });
}
ax_world *ax_create(const ax_config *config) {
    ax_world *w = nullptr;
    protect([&] { w = new ax_world(ptr(config)); });
    return w;
}
void ax_destroy(ax_world *world) {
    delete world;
}
int ax_configuration(const ax_world *world, ax_config *out) {
    return protect([&] { ptr(out) = ptr(world).config; });
}
int ax_reset(ax_world *world, const ax_config *config) {
    return protect([&] { ptr(world) = ax_world(ptr(config)); });
}
int ax_step(ax_world *world, uint32_t steps) {
    return protect([&] { ptr(world).advance(steps); });
}
int ax_bath(ax_world *world, double temperature, double tau) {
    return protect([&] { ptr(world).bath(temperature, tau); });
}
int ax_box(ax_world *world, double length, uint32_t boundary, int scale_positions) {
    return protect([&] { ptr(world).box(length, boundary, scale_positions != 0); });
}
int ax_apply(ax_world *world, const ax_brush *brush, uint32_t *affected) {
    return protect([&] {
        auto n = ptr(world).apply(ptr(brush));
        if (affected)
            *affected = n;
    });
}
int ax_replace(ax_world *world, const ax_body *sites, uint32_t count) {
    return protect([&] { ptr(world).replace(sites, count); });
}
int ax_update(ax_world *world, const ax_body *sites, uint32_t count) {
    return protect([&] { ptr(world).updateSites(sites, count); });
}
int ax_observe(ax_world *world, ax_stats *out) {
    return protect([&] {
        auto &w = ptr(world);
        w.analyze();
        ptr(out) = w.stats;
    });
}
int ax_read(ax_world *world, ax_body *out, uint32_t capacity) {
    return protect([&] {
        auto &w = ptr(world);
        ax::require(capacity >= w.count(), "Body buffer too small", AX_FULL);
        if (w.count())
            ptr(out);
        w.analyze();
        for (uint32_t i = 0; i < w.count(); i++) {
            auto &o = w.local[i];
            out[i] = {w.x[i], w.v[i], w.f[i], w.id[i], o.neighbors, o.ordered, o.dense, o.q};
        }
    });
}
int ax_pairs(const ax_world *world, ax_hpair *out, uint32_t capacity, uint32_t *count) {
    return protect([&] {
        auto &w = ptr(world);
        ax::require(w.config.material == AX_HYDROGEN, "Pair observables are available for H only");
        ptr(count) = uint32_t(w.bonds.size());
        if (!out && !capacity)
            return;
        ax::require(capacity >= *count, "Pair buffer too small", AX_FULL);
        if (*count) {
            ptr(out);
            std::copy(w.bonds.begin(), w.bonds.end(), out);
        }
    });
}
int ax_rdf(ax_world *world, double radius, double *out, uint32_t bins) {
    return protect([&] {
        ptr(out);
        ax::require(bins >= 1 && bins <= 16384, "Invalid bin count");
        ptr(world).rdf(radius, {out, bins});
    });
}
size_t ax_save_size(const ax_world *world) {
    if (!world) {
        error("Null world");
        return 0;
    }
    return 120 + 52 * world->count();
}
int ax_save(const ax_world *world, void *out, size_t capacity) {
    return protect([&] {
        auto &w = ptr(world);
        ax::require(out, "Null output buffer");
        auto bytes = w.save();
        ax::require(bytes.size() <= capacity, "Save buffer too small", AX_FULL);
        std::memcpy(out, bytes.data(), bytes.size());
    });
}
int ax_restore(ax_world *world, const void *data, size_t size) {
    return protect([&] {
        ax::require(data && size >= 120 && size <= 120 + 52 * AX_MAX_COUNT, "Invalid save length",
                    AX_BAD_SAVE);
        auto &w = ptr(world);
        static_cast<ax::World &>(w) = ax::World::load({static_cast<const uint8_t *>(data), size});
    });
}
}
