// Godot binding to the same paired solver used by Python and the C API.
// The integration thread never reads or writes Godot resources.
#include "axiom_response.h"
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_float64_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <future>
#include <string>
#include <cmath>

using namespace godot;
namespace {
Vector3 convert(axrp_vec v) {
    return {real_t(v.x), real_t(v.y), real_t(v.z)};
}

class AxiomResponse : public RefCounted {
    GDCLASS(AxiomResponse, RefCounted)
    axrp_world *w = nullptr;
    String last_error;
    std::future<std::string> task;
    bool ok(int status) {
        last_error = status ? String::utf8(axrp_error()) : String();
        return status == 0;
    }
    bool check(bool valid, const char *label) {
        if (!valid)
            last_error = String::utf8(label);
        return valid;
    }
    bool idle() { return check(!task.valid(), "Step in progress"); }
    bool native_path(const String &path) {
        return check(path.is_absolute_path() && !path.begins_with("res://") && !path.begins_with("user://"),
                     "An absolute path is required");
    }
    bool join(bool wait) {
        if (!task.valid())
            return true;
        if (!wait && task.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return false;
        try {
            std::string result = task.get();
            last_error = String::utf8(result.c_str());
        } catch (...) {
            last_error = "Could not join response worker";
        }
        return true;
    }

  protected:
    static void _bind_methods() {
        ClassDB::bind_method(D_METHOD("create", "file", "seed", "substeps", "workers"),
                             &AxiomResponse::create);
        ClassDB::bind_method(D_METHOD("error"), &AxiomResponse::error);
        ClassDB::bind_method(D_METHOD("info"), &AxiomResponse::info);
        ClassDB::bind_method(D_METHOD("read", "index"), &AxiomResponse::read);
        ClassDB::bind_method(D_METHOD("kick", "molecule", "delta_m_s"), &AxiomResponse::kick);
        ClassDB::bind_method(D_METHOD("reset", "seed", "substeps"), &AxiomResponse::reset);
        ClassDB::bind_method(D_METHOD("begin_step", "fs"), &AxiomResponse::begin_step);
        ClassDB::bind_method(D_METHOD("poll", "wait"), &AxiomResponse::poll);
        ClassDB::bind_method(D_METHOD("save_track", "file"), &AxiomResponse::save_track);
        ClassDB::bind_method(D_METHOD("event", "index"), &AxiomResponse::event);
    }

  public:
    ~AxiomResponse() override {
        join(true);
        axrp_close(w);
    }
    String error() const { return last_error; }
    bool create(const String &file, int64_t seed, int steps, int workers) {
        if (!idle() || !native_path(file) || !check(seed > 0, "Invalid seed"))
            return false;
        auto raw = file.utf8();
        axrp_world *next = file.get_extension().to_lower() == "axj"
                               ? axrp_restore(raw.get_data(), workers)
                               : axrp_open(raw.get_data(), uint64_t(seed), steps, workers);
        if (!ok(!next))
            return false;
        axrp_close(w);
        w = next;
        return true;
    }
    bool reset(int64_t seed, int steps) {
        return idle() && check(seed > 0, "Invalid seed") && ok(axrp_reset(w, uint64_t(seed), steps));
    }
    bool save_track(const String &file) {
        return idle() && native_path(file) && ok(axrp_save(w, file.utf8().get_data()));
    }
    bool kick(int id, const Vector3 &delta) {
        return idle() && ok(axrp_kick(w, id, {delta.x, delta.y, delta.z}));
    }
    bool begin_step(int fs) {
        if (!idle() || !check(w && fs > 0 && fs <= 16, "Invalid subtask"))
            return false;
        try {
            task = std::async(std::launch::async, [world = w, fs] {
                return axrp_advance(world, fs) == 0 ? std::string{} : std::string(axrp_error());
            });
        } catch (...) {
            return check(false, "Could not start response worker");
        }
        return true;
    }
    int poll(bool wait) {
        if (!join(wait))
            return 1;
        return last_error.is_empty() ? 0 : -1;
    }
    Dictionary event(int index) {
        axrp_impulse e;
        Dictionary d;
        if (!idle() || !ok(axrp_event(w, index, &e)))
            return d;
        d["at"] = e.time_fs;
        d["molecule"] = e.molecule;
        d["delta"] = convert(e.delta_m_s);
        d["work"] = e.work_eV;
        return d;
    }
    Dictionary info() {
        axrp_info i;
        Dictionary d;
        if (!idle() || !ok(axrp_describe(w, &i)))
            return d;
        d["steps"] = i.substeps;
        d["elapsed"] = i.elapsed_fs;
        d["events"] = i.impulses;
        d["seed"] = int64_t(i.seed);
        d["beads"] = i.beads;
        d["temperature"] = i.initial_temperature_K;
        d["box"] = convert(i.box);
        d["input_crc"] = i.input_crc32;
        d["traced"] = bool(i.traced);
        PackedInt32Array nuclei, electrons;
        for (int j = 0; j < 192; j++) {
            nuclei.append(i.proton[j]);
            electrons.append(i.electron[j]);
        }
        d["protons"] = nuclei;
        d["electrons"] = electrons;
        return d;
    }
    Dictionary read(int index) {
        axrp_frame f;
        Dictionary d;
        if (!idle() || !ok(axrp_read(w, index, &f)))
            return d;
        d["at"] = f.time_fs;
        d["count"] = f.impulses;
        d["work"] = f.work_eV;
        Array r, v;
        for (auto &arm : f.arm) {
            PackedVector3Array position, velocity;
            for (int i = 0; i < AXRP_N; i++) {
                position.push_back(convert(arm.position[i]));
                velocity.push_back(convert(arm.velocity[i]) * 100000.);
            }
            r.append(position);
            v.append(velocity);
        }
        // Compare centroids both in laboratory coordinates and after
        // aligning the centres of mass. All molecule masses are equal.
        // Perform both subtractions on unwrapped doubles. Convert to
        // float only for projection. The underlying world is unchanged.
        axrp_vec c{}, u{};
        for (int i = 0; i < AXRP_N; ++i) {
            const auto &a = f.arm[0].position[i], &b = f.arm[1].position[i];
            const auto &v0 = f.arm[0].velocity[i], &v1 = f.arm[1].velocity[i];
            c.x += (b.x - a.x) / AXRP_N;
            c.y += (b.y - a.y) / AXRP_N;
            c.z += (b.z - a.z) / AXRP_N;
            u.x += (v1.x - v0.x) / AXRP_N;
            u.y += (v1.y - v0.y) / AXRP_N;
            u.z += (v1.z - v0.z) / AXRP_N;
        }
        PackedFloat64Array delta, relative;
        PackedVector3Array aligned, aligned_v;
        for (int i = 0; i < AXRP_N; ++i) {
            const auto &a = f.arm[0].position[i], &b = f.arm[1].position[i];
            const auto &w = f.arm[1].velocity[i];
            delta.push_back(std::hypot(b.x - a.x, b.y - a.y, b.z - a.z));
            relative.push_back(std::hypot(b.x - a.x - c.x, b.y - a.y - c.y, b.z - a.z - c.z));
            aligned.push_back(convert({b.x - c.x, b.y - c.y, b.z - c.z}));
            aligned_v.push_back(convert({w.x - u.x, w.y - u.y, w.z - u.z}) * 100000.);
        }
        d["drift"] = std::hypot(c.x, c.y, c.z);
        d["aligned"] = aligned;
        d["aligned_v"] = aligned_v;
        d["relative"] = relative;
        d["delta"] = delta;
        d["r"] = r;
        d["v_ms"] = v;
        d["residual0"] = f.arm[0].residual_eV;
        d["residual1"] = f.arm[1].residual_eV;
        return d;
    }
};
void setup(ModuleInitializationLevel level) {
    if (level == MODULE_INITIALIZATION_LEVEL_SCENE)
        GDREGISTER_CLASS(AxiomResponse);
}
void cleanup(ModuleInitializationLevel) {
}
} // namespace
extern "C" GDExtensionBool GDE_EXPORT axiom_response_init(GDExtensionInterfaceGetProcAddress get_proc,
                                                          GDExtensionClassLibraryPtr library,
                                                          GDExtensionInitialization *init) {
    GDExtensionBinding::InitObject b(get_proc, library, init);
    b.register_initializer(setup);
    b.register_terminator(cleanup);
    b.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
    return b.init();
}
