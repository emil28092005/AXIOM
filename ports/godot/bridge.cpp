// GDExtension adapter. No knowledge of the Qt application, files, shaders
// or private simulation structures. The game uses the same public C ABI.
#include "axiom.h"
#include "axiom_cryo.h"
#include "axiom_wave.h"
#include "axiom_motion.h"
#include <numbers>
#include <thread>
#include <future>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

using namespace godot;
namespace {
ax_vec point(Vector3 v) {
    return {v.x, v.y, v.z};
}
Vector3 vector3(ax_vec v) {
    return {real_t(v.x), real_t(v.y), real_t(v.z)};
}
class AxiomWorld : public RefCounted {
    GDCLASS(AxiomWorld, RefCounted)
    ax_world *world = nullptr;
    String last_error;
    std::vector<ax_body> bodies;
    bool status(int e) {
        if (e == AX_OK) {
            last_error = String();
            return true;
        }
        last_error = String::utf8(ax_error());
        return false;
    }

  protected:
    static void _bind_methods() {
        ClassDB::bind_method(D_METHOD("create_sample", "material", "layout", "count", "seed"),
                             &AxiomWorld::create_sample);
        ClassDB::bind_method(D_METHOD("advance", "steps"), &AxiomWorld::advance);
        ClassDB::bind_method(D_METHOD("bath", "target", "tau"), &AxiomWorld::bath);
        ClassDB::bind_method(D_METHOD("edit", "tool", "center", "direction", "radius", "amount"),
                             &AxiomWorld::edit);
        ClassDB::bind_method(D_METHOD("box", "side", "periodic", "scale_positions"), &AxiomWorld::box);
        ClassDB::bind_method(D_METHOD("set_sites", "ids", "positions", "velocities"), &AxiomWorld::set_sites);
        ClassDB::bind_method(D_METHOD("data"), &AxiomWorld::data);
        ClassDB::bind_method(D_METHOD("checkpoint"), &AxiomWorld::checkpoint);
        ClassDB::bind_method(D_METHOD("restore", "state"), &AxiomWorld::restore);
        ClassDB::bind_method(D_METHOD("error"), &AxiomWorld::error);
    }

  public:
    AxiomWorld() {
        ax_config c{};
        if (ax_defaults(AX_ARGON, AX_EMPTY, 0, &c) == AX_OK)
            world = ax_create(&c);
    }
    ~AxiomWorld() override { ax_destroy(world); }
    bool create_sample(int material, int layout, int count, int64_t seed) {
        ax_config c{};
        if (!status(ax_defaults(material, layout, count, &c)))
            return false;
        c.seed = uint64_t(seed);
        return status(ax_reset(world, &c));
    }
    bool advance(int steps) { return status(ax_step(world, steps)); }
    bool bath(double target, double tau) { return status(ax_bath(world, target, tau)); }
    bool box(double side, bool periodic, bool scale) {
        return status(ax_box(world, side, periodic ? AX_PERIODIC : AX_WALLS, scale));
    }
    int edit(int tool, Vector3 center, Vector3 direction, double radius, double amount) {
        ax_brush b{uint32_t(tool), point(center), point(direction), radius, amount};
        uint32_t n = 0;
        if (!status(ax_apply(world, &b, &n)))
            return -1;
        return int(n);
    }
    PackedByteArray checkpoint() {
        PackedByteArray b;
        b.resize(int64_t(ax_save_size(world)));
        if (!status(ax_save(world, b.ptrw(), size_t(b.size()))))
            return {};
        return b;
    }
    bool restore(PackedByteArray b) { return status(ax_restore(world, b.ptr(), size_t(b.size()))); }
    String error() const { return last_error; }
    bool set_sites(PackedInt32Array ids, PackedVector3Array positions, PackedVector3Array velocities) {
        if (ids.size() > AX_MAX_COUNT || positions.size() != ids.size() || velocities.size() != ids.size()) {
            last_error = "Expected one position and velocity for each ID";
            return false;
        }
        bodies.resize(size_t(ids.size()));
        for (int i = 0; i < ids.size(); i++) {
            bodies[i].id = uint32_t(ids[i]);
            bodies[i].position = point(positions[i]);
            bodies[i].velocity = point(velocities[i]);
        }
        return status(ax_update(world, bodies.data(), uint32_t(bodies.size())));
    }
    Dictionary data() {
        ax_config c;
        ax_stats s;
        ax_properties m;
        if (!status(ax_configuration(world, &c)) || !status(ax_observe(world, &s)) ||
            !status(ax_properties_of(c.material, &m)))
            return {};
        bodies.resize(s.count);
        if (!status(ax_read(world, bodies.data(), s.count)))
            return {};
        PackedVector3Array positions, velocities, forces;
        PackedInt32Array ids;
        PackedFloat32Array order;
        PackedByteArray tags;
        positions.resize(s.count);
        velocities.resize(s.count);
        forces.resize(s.count);
        order.resize(s.count);
        ids.resize(s.count);
        tags.resize(s.count);
        double x = 0, y = 0, z = 0;
        for (uint32_t i = 0; i < s.count; i++) {
            const auto &b = bodies[i];
            x += b.position.x;
            y += b.position.y;
            z += b.position.z;
            positions.set(i, vector3(b.position));
            velocities.set(i, vector3(b.velocity));
            forces.set(i, vector3(b.force));
            order.set(i, float(b.order));
            tags.set(i, b.ordered ? 2 : (b.dense ? 1 : 0));
            ids.set(i, int32_t(b.id));
        }
        Dictionary info;
        info["positions"] = positions;
        info["velocities"] = velocities;
        info["forces"] = forces;
        info["ids"] = ids;
        info["order"] = order;
        info["tags"] = tags;
        info["count"] = int(s.count);
        info["material"] = int(c.material);
        info["steps"] = int64_t(s.steps);
        info["time"] = s.time;
        info["temperature"] = s.temperature;
        info["target"] = c.temperature;
        info["box"] = c.box;
        info["step"] = c.step;
        info["spacing"] = m.spacing;
        info["mass"] = c.mass;
        info["center"] = s.count ? vector3({x / s.count, y / s.count, z / s.count}) : Vector3{};
        info["drift"] = s.count ? vector3(s.momentum) / real_t(c.mass * s.count) : Vector3{};
        info["largest"] = int(s.largest);
        info["ordered"] = int(s.ordered);
        info["dense"] = int(s.dense);
        info["potential"] = s.potential;
        info["kinetic"] = s.kinetic;
        info["work"] = s.work;
        info["heat"] = s.heat;
        if (c.material == AX_HYDROGEN) {
            ax_hpair pairs[AX_MAX_H_PAIRS];
            uint32_t count = 0;
            if (!status(ax_pairs(world, pairs, AX_MAX_H_PAIRS, &count)))
                return {};
            Array connections;
            for (uint32_t i = 0; i < count; i++)
                if (pairs[i].bound) {
                    Dictionary row;
                    row["ids"] = Vector2i(pairs[i].first, pairs[i].second);
                    row["distance"] = pairs[i].distance;
                    row["singlet"] = pairs[i].singlet;
                    connections.push_back(row);
                }
            info["bonds"] = connections;
        }
        return info;
    }
};
class AxiomCrystal : public RefCounted {
    GDCLASS(AxiomCrystal, RefCounted)
    ax_cryo *sample = nullptr;
    String last_error;
    bool ok(int e) {
        last_error = e == AX_OK ? String() : String::utf8(ax_error());
        return e == AX_OK;
    }

  protected:
    static void _bind_methods() {
        ClassDB::bind_method(D_METHOD("restore", "state"), &AxiomCrystal::restore);
        ClassDB::bind_method(D_METHOD("checkpoint"), &AxiomCrystal::checkpoint);
        ClassDB::bind_method(D_METHOD("advance", "sweeps"), &AxiomCrystal::advance);
        ClassDB::bind_method(D_METHOD("bath", "target"), &AxiomCrystal::bath);
        ClassDB::bind_method(D_METHOD("refine"), &AxiomCrystal::refine);
        ClassDB::bind_method(D_METHOD("isobaric", "sweeps", "pressure", "width"), &AxiomCrystal::isobaric);
        ClassDB::bind_method(D_METHOD("data"), &AxiomCrystal::data);
        ClassDB::bind_method(D_METHOD("scatter", "k"), &AxiomCrystal::scatter);
        ClassDB::bind_method(D_METHOD("angular_map", "radius", "width", "height"),
                             &AxiomCrystal::angular_map);
        ClassDB::bind_method(D_METHOD("error"), &AxiomCrystal::error);
    }

  public:
    ~AxiomCrystal() override { ax_cryo_destroy(sample); }
    String error() const { return last_error; }
    bool restore(PackedByteArray b) {
        auto fresh = ax_cryo_load(b.ptr(), size_t(b.size()));
        if (!fresh)
            return ok(AX_BAD_SAVE);
        ax_cryo_destroy(sample);
        sample = fresh;
        return ok(AX_OK);
    }
    PackedByteArray checkpoint() {
        auto size = ax_cryo_save_size(sample);
        if (!size) {
            ok(AX_INVALID);
            return {};
        }
        PackedByteArray b;
        b.resize(int64_t(size));
        if (!ok(ax_cryo_save(sample, b.ptrw(), size)))
            return {};
        return b;
    }
    bool advance(int n) { return ok(ax_cryo_run(sample, n)); }
    bool bath(double t) { return ok(ax_cryo_bath(sample, t)); }
    bool refine() { return ok(ax_cryo_refine(sample)); }
    Dictionary isobaric(int sweeps, double pressure, double width) {
        ax_volume_stats v{};
        if (!ok(ax_cryo_isobaric(sample, sweeps, pressure, width, &v)))
            return {};
        Dictionary out;
        out["accepted"] = v.accepted;
        out["limited"] = v.limited;
        out["mean_volume"] = v.mean_volume_A3;
        out["variance_volume"] = v.variance_volume_A6;
        return out;
    }
    Dictionary data() {
        ax_sample s{};
        if (!ok(ax_cryo_observe(sample, &s)))
            return {};
        Dictionary out;
        out["temperature"] = s.temperature;
        out["beads"] = s.beads;
        out["sweeps"] = int64_t(s.sweeps);
        out["box"] = s.box;
        out["molar_volume"] = s.box * s.box * s.box * .602214076 / 32.;
        out["pressure_MPa"] = s.pressure_MPa;
        out["energy_K"] = s.kinetic_K + s.potential_K;
        out["radius"] = s.radius_A;
        out["bragg"] = s.bragg;
        out["q6"] = s.q6;
        PackedVector3Array pts;
        PackedInt32Array protons, electrons;
        for (auto p : s.centroid)
            pts.append(vector3(p));
        for (auto id : s.proton)
            protons.append(int32_t(id));
        for (auto id : s.electron)
            electrons.append(int32_t(id));
        out["positions"] = pts;
        out["protons"] = protons;
        out["electrons"] = electrons;
        return out;
    }
    double scatter(Vector3 wave) {
        ax_vec v = point(wave);
        double intensity = 0;
        return ok(ax_cryo_scatter(sample, &v, &intensity, 1)) ? intensity : -1.;
    }
    PackedFloat32Array angular_map(double radius, int w, int h) {
        if (!std::isfinite(radius) || radius <= 0 || radius > 64 || w < 2 || h < 2 || w > 256 || h > 256) {
            last_error = "Angular grid outside range";
            return {};
        }
        // For even widths, each point in the south is the antipode
        // of a point in the north. I(-q)=I(q) for real site weights.
        const int n = w * h, rows = w % 2 ? h : (h + 1) / 2;
        const int unique = rows * w;
        std::vector<ax_vec> k;
        k.reserve(size_t(unique));
        std::vector<double> intensity(unique);
        for (int y = 0; y < rows; ++y)
            for (int x = 0; x < w; ++x) {
                double lon = 2 * std::numbers::pi * ((x + .5) / w - .5);
                double lat = std::numbers::pi * (.5 - (y + .5) / h);
                k.push_back({radius * std::sin(lon) * std::cos(lat), radius * std::sin(lat),
                             radius * std::cos(lon) * std::cos(lat)});
            }
        ax_cryo_config cfg{};
        if (!ok(ax_cryo_configuration(sample, &cfg)))
            return {};
        // Copy immutable site data once per work unit. The owning thread
        // cannot change the sample until all worker reads have joined.
        int jobs =
            unique * cfg.beads > 32000 ? std::clamp(int(std::thread::hardware_concurrency() / 2), 1, 4) : 1;
        auto fill = [&](int i) {
            int from = i * unique / jobs, last = (i + 1) * unique / jobs;
            int rc = ax_cryo_scatter(sample, k.data() + from, intensity.data() + from, last - from);
            return rc == AX_OK ? std::string{} : std::string(ax_error());
        };
        try {
            std::vector<std::future<std::string>> tasks;
            for (int i = 1; i < jobs; ++i)
                tasks.emplace_back(std::async(std::launch::async, fill, i));
            auto message = fill(0);
            for (auto &task : tasks) {
                auto failure = task.get();
                if (!failure.empty())
                    message = failure;
            }
            if (!message.empty()) {
                last_error = String::utf8(message.c_str());
                return {};
            }
        } catch (const std::exception &e) {
            last_error = String::utf8(e.what());
            return {};
        }
        PackedFloat32Array out;
        out.resize(n);
        float *pixels = out.ptrw();
        std::copy(intensity.begin(), intensity.end(), pixels);
        for (int y = rows; y < h; ++y)
            for (int x = 0; x < w; ++x)
                pixels[w * y + x] = pixels[w * (h - 1 - y) + (x + w / 2) % w];
        return out;
    }
};
// The saved buffers are the integration boundary. No ownership or Godot
// objects are shared between the two independent trajectories of a shot.
class AxiomMotion : public RefCounted {
    GDCLASS(AxiomMotion, RefCounted)
    ax_motion *cloud = nullptr;
    String last_error;
    bool ok(int e) {
        last_error = e == AX_OK ? String() : String::utf8(ax_error());
        return e == AX_OK;
    }
    bool replace(ax_motion *next) {
        if (!next)
            return ok(AX_BAD_SAVE);
        ax_motion_destroy(cloud);
        cloud = next;
        return ok(AX_OK);
    }
    bool start(PackedByteArray b, bool use_file, double t, int64_t seed) {
        auto q = ax_cryo_load(b.ptr(), size_t(b.size()));
        if (!q)
            return ok(AX_BAD_SAVE);
        ax_cryo_config cfg{};
        bool ready = ok(ax_cryo_configuration(q, &cfg)) &&
                     replace(ax_motion_launch(q, use_file ? cfg.temperature : t,
                                              use_file ? cfg.seed : uint64_t(seed)));
        ax_cryo_destroy(q);
        return ready;
    }

  protected:
    static void _bind_methods() {
        ClassDB::bind_method(D_METHOD("launch", "axq"), &AxiomMotion::launch);
        ClassDB::bind_method(D_METHOD("prepare", "axq", "temperature", "seed"), &AxiomMotion::prepare);
        ClassDB::bind_method(D_METHOD("restore", "axk"), &AxiomMotion::restore);
        ClassDB::bind_method(D_METHOD("checkpoint"), &AxiomMotion::checkpoint);
        ClassDB::bind_method(D_METHOD("advance", "steps", "dt", "temperature", "tau"), &AxiomMotion::advance);
        ClassDB::bind_method(D_METHOD("resize", "box"), &AxiomMotion::resize);
        ClassDB::bind_method(D_METHOD("kick", "molecule", "delta"), &AxiomMotion::kick);
        ClassDB::bind_method(D_METHOD("project", "beads", "temperature", "seed"), &AxiomMotion::project);
        ClassDB::bind_method(D_METHOD("data"), &AxiomMotion::data);
        ClassDB::bind_method(D_METHOD("error"), &AxiomMotion::error);
    }

  public:
    ~AxiomMotion() override { ax_motion_destroy(cloud); }
    String error() const { return last_error; }
    bool launch(PackedByteArray b) { return start(b, true, 0, 0); }
    bool prepare(PackedByteArray b, double temperature, int64_t seed) {
        return start(b, false, temperature, seed);
    }
    bool restore(PackedByteArray b) { return replace(ax_motion_load(b.ptr(), size_t(b.size()))); }
    PackedByteArray checkpoint() {
        auto n = ax_motion_save_size(cloud);
        PackedByteArray b;
        b.resize(int64_t(n));
        if (!n || !ok(ax_motion_save(cloud, b.ptrw(), n))) {
            if (!n)
                ok(AX_INVALID);
            return {};
        }
        return b;
    }
    bool advance(int steps, double dt, double temperature, double tau) {
        return ok(ax_motion_run(cloud, steps, dt, temperature, tau));
    }
    bool resize(double side) { return ok(ax_motion_box(cloud, side)); }
    bool kick(int id, Vector3 delta) { return ok(ax_motion_kick(cloud, id, point(delta))); }
    PackedByteArray project(int beads, double temperature, int64_t seed) {
        auto q = ax_motion_project(cloud, beads, temperature, uint64_t(seed));
        if (!q) {
            ok(AX_INVALID);
            return {};
        }
        auto n = ax_cryo_save_size(q);
        PackedByteArray b;
        b.resize(int64_t(n));
        bool ready = ok(ax_cryo_save(q, b.ptrw(), n));
        ax_cryo_destroy(q);
        return ready ? b : PackedByteArray();
    }
    Dictionary data() {
        ax_motion_frame f{};
        if (!ok(ax_motion_read(cloud, &f)))
            return {};
        Dictionary out;
        out["time"] = f.time;
        out["steps"] = int64_t(f.steps);
        out["box"] = f.box;
        out["temperature"] = f.temperature;
        out["kinetic"] = f.kinetic;
        out["potential"] = f.potential;
        out["heat"] = f.heat;
        out["work"] = f.work;
        out["balance"] = f.kinetic + f.potential - f.work - f.heat;
        out["closest"] = f.closest;
        out["q6"] = f.q6;
        out["momentum"] = vector3(f.momentum);
        PackedVector3Array pts, speeds, forces;
        PackedInt32Array protons, electrons;
        for (auto v : f.position)
            pts.append(vector3(v));
        for (auto v : f.velocity)
            speeds.append(vector3(v));
        for (auto v : f.force)
            forces.append(vector3(v));
        for (auto id : f.proton)
            protons.append(int32_t(id));
        for (auto id : f.electron)
            electrons.append(int32_t(id));
        out["positions"] = pts;
        out["velocities"] = speeds;
        out["forces"] = forces;
        out["protons"] = protons;
        out["electrons"] = electrons;
        return out;
    }
};

class AxiomWave : public RefCounted {
    GDCLASS(AxiomWave, RefCounted)
    ax_wave *grid = nullptr;
    String last_error;
    std::vector<double> p;
    std::vector<uint8_t> solid;
    bool ok(int status) {
        last_error = status == AX_OK ? String() : String::utf8(ax_error());
        return status == AX_OK;
    }

  protected:
    static void _bind_methods() {
        ClassDB::bind_method(
            D_METHOD("create_sample", "width", "height", "sponge", "dx_mm", "dt_us", "density", "bulk_MPa"),
            &AxiomWave::create_sample);
        ClassDB::bind_method(D_METHOD("pulse", "pos", "sigma", "Pa"), &AxiomWave::pulse);
        ClassDB::bind_method(D_METHOD("disk", "pos", "radius", "solid"), &AxiomWave::disk);
        ClassDB::bind_method(D_METHOD("reset", "clear_walls"), &AxiomWave::reset);
        ClassDB::bind_method(D_METHOD("advance", "steps"), &AxiomWave::advance);
        ClassDB::bind_method(D_METHOD("listen", "steps", "x", "y"), &AxiomWave::listen);
        ClassDB::bind_method(D_METHOD("field"), &AxiomWave::field);
        ClassDB::bind_method(D_METHOD("data"), &AxiomWave::data);
        ClassDB::bind_method(D_METHOD("error"), &AxiomWave::error);
    }

  public:
    ~AxiomWave() override { ax_wave_destroy(grid); }
    String error() const { return last_error; }
    bool create_sample(int w, int h, int sponge, double dx, double dt, double density, double bulk) {
        ax_wave_config cfg{uint32_t(w), uint32_t(h), uint32_t(sponge), dx, dt, density, bulk};
        ax_wave *q = ax_wave_create(&cfg);
        if (!ok(q ? AX_OK : AX_INVALID))
            return false;
        ax_wave_destroy(grid);
        grid = q;
        p.resize(w * h);
        solid.resize(w * h);
        return true;
    }
    bool pulse(Vector2 pos, double sigma, double value) {
        return ok(ax_wave_pulse(grid, pos.x, pos.y, sigma, value));
    }
    bool disk(Vector2 pos, double radius, bool filled) {
        return ok(ax_wave_disk(grid, pos.x, pos.y, radius, filled));
    }
    bool reset(bool clear) { return ok(ax_wave_reset(grid, clear)); }
    bool advance(int n) { return ok(ax_wave_advance(grid, n, 0, 0, nullptr, 0)); }
    PackedFloat32Array listen(int n, int x, int y) {
        PackedFloat32Array out;
        if (n < 1 || n > 100000) {
            last_error = "Bad number of wave steps";
            return out;
        }
        std::vector<double> trace(n);
        if (!ok(ax_wave_advance(grid, n, x, y, trace.data(), n)))
            return out;
        out.resize(n);
        std::copy(trace.begin(), trace.end(), out.ptrw());
        return out;
    }
    // Interleaved pressure in Pa and solid fraction for Image.FORMAT_RGF.
    PackedFloat32Array field() {
        PackedFloat32Array out;
        if (!ok(ax_wave_read(grid, p.data(), solid.data(), p.size())))
            return out;
        out.resize(2 * p.size());
        float *a = out.ptrw();
        for (size_t i = 0; i < p.size(); ++i) {
            *a++ = float(p[i]);
            *a++ = float(solid[i]);
        }
        return out;
    }
    Dictionary data() {
        Dictionary d;
        ax_wave_stats stats;
        if (!ok(ax_wave_observe(grid, &stats)))
            return d;
        d["steps"] = int64_t(stats.steps);
        d["time_us"] = stats.time_us;
        d["speed"] = stats.speed_m_s;
        d["courant"] = stats.courant;
        d["energy_J_m"] = stats.energy_J_m;
        return d;
    }
};
void setup(ModuleInitializationLevel level) {
    if (level == MODULE_INITIALIZATION_LEVEL_SCENE) {
        GDREGISTER_CLASS(AxiomWorld);
        GDREGISTER_CLASS(AxiomCrystal);
        GDREGISTER_CLASS(AxiomWave);
        GDREGISTER_CLASS(AxiomMotion);
    }
}
void cleanup(ModuleInitializationLevel) {}
} // namespace
extern "C" GDExtensionBool GDE_EXPORT axiom_init(GDExtensionInterfaceGetProcAddress get_proc,
                                                 GDExtensionClassLibraryPtr library,
                                                 GDExtensionInitialization *init) {
    GDExtensionBinding::InitObject b(get_proc, library, init);
    b.register_initializer(setup);
    b.register_terminator(cleanup);
    b.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
    return b.init();
}
