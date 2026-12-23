// The same public, Qt-free C interface used by the desktop experiment.
// Positions and velocities are in AXIOM's x,y,z axes and angstrom/fs units.
#include "axiom96.h"
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <climits>

using namespace godot;
namespace {
Vector3 convert(const ax96_vector &v) {
    return {real_t(v.x), real_t(v.y), real_t(v.z)};
}
class AxiomLayers : public RefCounted {
    GDCLASS(AxiomLayers, RefCounted)
    ax96_world *w = nullptr;
    String last_error;
    bool ok(int status) {
        last_error = status ? String::utf8(ax96_error()) : String();
        return status == 0;
    }
    bool path_ok(const String &path) {
        // Only accept native filesystem paths, never implicit res:// or user:// strings.
        if (path.is_absolute_path() && !path.begins_with("res://") && !path.begins_with("user://"))
            return true;
        last_error = "An absolute path is required";
        return false;
    }

  protected:
    static void _bind_methods() {
        ClassDB::bind_method(D_METHOD("create", "source", "seed"), &AxiomLayers::create);
        ClassDB::bind_method(D_METHOD("origin"), &AxiomLayers::origin);
        ClassDB::bind_method(D_METHOD("push", "layer", "angle", "strength"), &AxiomLayers::push);
        ClassDB::bind_method(D_METHOD("advance", "ticks"), &AxiomLayers::advance);
        ClassDB::bind_method(D_METHOD("read", "index"), &AxiomLayers::read);
        ClassDB::bind_method(D_METHOD("undo"), &AxiomLayers::undo);
        ClassDB::bind_method(D_METHOD("save_track", "file"), &AxiomLayers::save_track);
        ClassDB::bind_method(D_METHOD("restore_track", "file"), &AxiomLayers::restore_track);
        ClassDB::bind_method(D_METHOD("branch", "folder"), &AxiomLayers::branch);
        ClassDB::bind_method(D_METHOD("error"), &AxiomLayers::error);
    }

  public:
    ~AxiomLayers() override { ax96_close(w); }
    String error() const { return last_error; }
    bool create(const String &path, int64_t seed) {
        if (seed < 0) {
            last_error = "Negative seed";
            return false;
        }
        if (!path_ok(path))
            return false;
        auto next = ax96_open(path.utf8().get_data(), uint64_t(seed));
        if (!ok(next ? 0 : -1))
            return false;
        ax96_close(w);
        w = next;
        return true;
    }
    Dictionary origin() {
        Dictionary d;
        ax96_origin src{};
        if (!ok(ax96_info(w, &src)))
            return d;
        PackedInt32Array protons, electrons, layers;
        for (int i = 0; i < AX96_COUNT; ++i) {
            layers.push_back(src.layer[i]);
            for (int j : {i * 2, i * 2 + 1}) {
                protons.push_back(src.proton[j]);
                electrons.push_back(src.electron[j]);
            }
        }
        d["layer"] = layers;
        d["proton"] = protons;
        d["electron"] = electrons;
        d["seed"] = String::num_uint64(src.seed);
        d["box"] = convert(src.box);
        return d;
    }
    bool push(int layer, int angle, int strength) { return ok(ax96_push(w, layer, angle, strength)); }
    bool advance(int ticks) { return ok(ax96_steps(w, ticks)); }
    Dictionary read(int index) {
        ax96_frame f{};
        Dictionary d;
        int layer = 0, angle = 0, strength = 0;
        if (!ok(ax96_read(w, index, &f)) || !ok(ax96_settings(w, &layer, &angle, &strength)))
            return d;
        PackedVector3Array positions, velocities;
        positions.resize(AX96_COUNT);
        velocities.resize(AX96_COUNT);
        for (int i = 0; i < AX96_COUNT; ++i) {
            positions.set(i, convert(f.position[i]));
            velocities.set(i, convert(f.velocity[i]));
        }
        d["position"] = positions;
        d["velocity"] = velocities;
        d["time_fs"] = f.time_fs;
        d["elapsed_fs"] = f.elapsed_fs;
        d["layer"] = f.layer;
        d["angle"] = f.angle_deg;
        d["strength"] = f.strength;
        d["current_layer"] = layer;
        d["current_angle"] = angle;
        d["current_strength"] = strength;
        d["remaining"] = ax96_remaining(w);
        d["length"] = ax96_length(w);
        d["sequence"] = String::utf8(f.sequence, 6);
        d["hcp"] = f.hcp;
        d["fcc"] = f.fcc;
        d["temperature_K"] = f.temperature_K;
        d["heat_eV"] = f.heat_eV;
        d["work_eV"] = f.work_eV;
        d["drift_eV"] = f.drift_eV;
        d["dx_A"] = f.dx_A;
        d["dy_A"] = f.dy_A;
        return d;
    }
    bool undo() { return ok(ax96_undo(w)); }
    bool save_track(const String &path) {
        return path_ok(path) && ok(ax96_save(w, path.utf8().get_data()));
    }
    bool restore_track(const String &path) {
        return path_ok(path) && ok(ax96_load(w, path.utf8().get_data()));
    }
    bool branch(const String &path) {
        return path_ok(path) && ok(ax96_branch(w, path.utf8().get_data()));
    }
};
void setup(ModuleInitializationLevel level) {
    if (level == MODULE_INITIALIZATION_LEVEL_SCENE)
        GDREGISTER_CLASS(AxiomLayers);
}
void cleanup(ModuleInitializationLevel) {}
} // namespace
extern "C" GDExtensionBool GDE_EXPORT axiom_layers_init(GDExtensionInterfaceGetProcAddress get_proc,
                                                        GDExtensionClassLibraryPtr library,
                                                        GDExtensionInitialization *init) {
    GDExtensionBinding::InitObject b(get_proc, library, init);
    b.register_initializer(setup);
    b.register_terminator(cleanup);
    b.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
    return b.init();
}
