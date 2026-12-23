// Native binding to the same unbounded world as the SDK. No Godot
// operations in the worker. Join before any query, rewind or disposal.
#include "axiom_vacuum.h"
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <cmath>
#include <future>
#include <string>

using namespace godot;
namespace {
Vector3 vec(axvc_vec x) {
    return {real_t(x.x), real_t(x.y), real_t(x.z)};
}

class AxiomVacuum : public RefCounted {
    GDCLASS(AxiomVacuum, RefCounted)
    axvc_world *world = nullptr;
    String last;
    std::future<std::string> task;
    bool ok(int status) {
        last = status ? String::utf8(axvc_error()) : String();
        return !status;
    }
    bool check(bool valid, const char *label) {
        if (!valid)
            last = String::utf8(label);
        return valid;
    }
    bool idle() { return check(!task.valid(), "Step in progress"); }
    bool native_path(const String &path) {
        return check(path.is_absolute_path() && !path.begins_with("res://") && !path.begins_with("user://"),
                     "An absolute path is required");
    }

  protected:
    static void _bind_methods() {
        ClassDB::bind_method(D_METHOD("create", "file", "release_fs", "width", "tau1", "tau2", "steps"),
                             &AxiomVacuum::create);
        ClassDB::bind_method(D_METHOD("error"), &AxiomVacuum::error);
        ClassDB::bind_method(D_METHOD("info"), &AxiomVacuum::info);
        ClassDB::bind_method(D_METHOD("event", "index"), &AxiomVacuum::event);
        ClassDB::bind_method(D_METHOD("read", "index"), &AxiomVacuum::read);
        ClassDB::bind_method(D_METHOD("trim", "fs", "clear_hits"), &AxiomVacuum::trim);
        ClassDB::bind_method(D_METHOD("kick", "molecule", "delta_m_s"), &AxiomVacuum::kick);
        ClassDB::bind_method(D_METHOD("radial", "molecule", "speed"), &AxiomVacuum::radial);
        ClassDB::bind_method(D_METHOD("begin_step", "fs"), &AxiomVacuum::begin_step);
        ClassDB::bind_method(D_METHOD("poll", "wait"), &AxiomVacuum::poll);
        ClassDB::bind_method(D_METHOD("save_track", "file"), &AxiomVacuum::save_track);
    }

  public:
    ~AxiomVacuum() override {
        poll(true);
        axvc_close(world);
    }
    String error() const { return last; }
    bool create(const String &file, int release, double width, double first, double second, int steps) {
        if (!idle() || !native_path(file))
            return false;
        axvc_plan p{width, first, second, uint32_t(release), uint32_t(steps)};
        const auto text = file.utf8();
        axvc_world *next = file.get_extension().to_lower() == "axu" ? axvc_restore(text.get_data())
                                                                    : axvc_open(text.get_data(), &p);
        if (!ok(!next))
            return false;
        axvc_close(world);
        world = next;
        return true;
    }
    bool save_track(const String &file) {
        return idle() && native_path(file) && ok(axvc_save(world, file.utf8().get_data()));
    }
    bool trim(int fs, bool clear) { return idle() && ok(axvc_trim(world, fs, clear)); }
    bool kick(int id, const Vector3 &dv) { return idle() && ok(axvc_kick(world, id, {dv.x, dv.y, dv.z})); }
    bool radial(int id, double speed) {
        axvc_frame f;
        if (!idle() || !check(id > 0 && id <= AXVC_N, "Invalid molecule") || !ok(axvc_read(world, -1, &f)))
            return false;
        auto p = f.position[id - 1];
        const double x = p.x - f.center.x, y = p.y - f.center.y, z = p.z - f.center.z;
        const double norm = std::sqrt(x * x + y * y + z * z);
        if (!check(norm > 1.e-12, "Molecule at the center"))
            return false;
        return ok(axvc_kick(world, id, {x * speed / norm, y * speed / norm, z * speed / norm}));
    }
    bool begin_step(int fs) {
        if (!idle() || !check(world && fs > 0 && fs <= 200 && fs % 20 == 0, "Invalid block"))
            return false;
        try {
            task = std::async(std::launch::async, [w = world, fs] {
                return axvc_advance(w, fs) == 0 ? std::string{} : std::string(axvc_error());
            });
        } catch (...) {
            return check(false, "Could not start worker");
        }
        return true;
    }
    int poll(bool wait) {
        if (!task.valid())
            return 0;
        if (!wait && task.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return 1;
        try {
            auto result = task.get();
            last = String::utf8(result.c_str());
        } catch (...) {
            last = "Could not join vacuum worker";
        }
        return last.is_empty() ? 0 : -1;
    }
    Dictionary event(int index) {
        axvc_hit h;
        Dictionary d;
        if (!idle() || !ok(axvc_event(world, index, &h)))
            return d;
        d["at"] = h.time_fs;
        d["molecule"] = h.molecule;
        d["delta"] = vec(h.delta_m_s);
        d["work"] = h.work_K;
        return d;
    }
    Dictionary info() {
        axvc_info i;
        Dictionary d;
        if (!idle() || !ok(axvc_describe(world, &i)))
            return d;
        d["steps"] = i.plan.substeps;
        d["elapsed"] = i.elapsed_fs;
        d["events"] = i.hits;
        d["width"] = i.plan.sigma_A;
        d["release"] = i.plan.release_fs;
        d["first"] = i.plan.first_tau_fs;
        d["second"] = i.plan.second_tau_fs;
        PackedInt32Array protons, electrons;
        for (int j = 0; j < 2 * AXVC_N; ++j) {
            protons.push_back(i.proton[j]);
            electrons.push_back(i.electron[j]);
        }
        Array seeds;
        for (auto seed : i.chamber_seed)
            seeds.append(int64_t(seed));
        d["p"] = protons;
        d["e"] = electrons;
        d["seeds"] = seeds;
        return d;
    }
    Dictionary read(int index) {
        Dictionary d;
        axvc_frame f;
        if (!idle() || !ok(axvc_read(world, index, &f)))
            return d;
        d["at"] = f.time_fs;
        d["count"] = f.hits;
        d["largest"] = f.largest;
        d["groups"] = f.groups;
        d["edges"] = f.edges;
        d["outer"] = int(f.outer) - 1;
        d["total"] = (f.kinetic_K + f.localization_K + f.potential_K) / AXVC_N;
        d["energy"] = f.kinetic_K / AXVC_N;
        d["local"] = f.localization_K / AXVC_N;
        d["potential"] = f.potential_K / AXVC_N;
        d["heat"] = f.heat_K / AXVC_N;
        d["work"] = f.work_K / AXVC_N;
        d["residual"] = f.residual_K / AXVC_N;
        d["radius"] = f.radius_A;
        d["center"] = vec(f.center);
        d["drift"] = vec(f.drift) * 100000.;
        PackedVector3Array r, v;
        for (int i = 0; i < AXVC_N; ++i) {
            r.push_back(vec(f.position[i]));
            v.push_back(vec(f.velocity[i]) * 100000.);
        }
        d["r"] = r;
        d["v"] = v;
        return d;
    }
};

void setup(ModuleInitializationLevel level) {
    if (level == MODULE_INITIALIZATION_LEVEL_SCENE)
        GDREGISTER_CLASS(AxiomVacuum);
}
void cleanup(ModuleInitializationLevel) {
}
} // namespace
extern "C" GDExtensionBool GDE_EXPORT axiom_vacuum_init(GDExtensionInterfaceGetProcAddress get_proc,
                                                        GDExtensionClassLibraryPtr library,
                                                        GDExtensionInitialization *init) {
    GDExtensionBinding::InitObject b(get_proc, library, init);
    b.register_initializer(setup);
    b.register_terminator(cleanup);
    b.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
    return b.init();
}
