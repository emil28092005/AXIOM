// Small, engine-independent bridge to the exact same integration routine
// as the classical laboratory. No Python or subprocess is needed for a tick.
#include "axiom_triad.h"
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_float64_array.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <zlib.h>

using namespace godot;
namespace {
struct Surface {
    axtr_surface grid;
};

class AxiomTriad : public RefCounted {
    GDCLASS(AxiomTriad, RefCounted)
    std::unique_ptr<Surface> surface;

  protected:
    static void _bind_methods() {
        ClassDB::bind_method(D_METHOD("checksum", "data", "end"), &AxiomTriad::checksum);
        ClassDB::bind_method(D_METHOD("set_surface", "data"), &AxiomTriad::set_surface);
        ClassDB::bind_method(D_METHOD("steps", "state", "count"), &AxiomTriad::steps);
    }

  public:
    int64_t checksum(const PackedByteArray &data, int64_t end) const {
        if (end < 0 || end > data.size())
            return -1;
        return crc32_z(0, data.ptr(), size_t(end));
    }

    bool set_surface(const PackedByteArray &data) {
        surface.reset();
        if (data.size() != sizeof(axtr_surface))
            return false;
        auto model = std::make_unique<Surface>();
        std::memcpy(model->grid, data.ptr(), sizeof(axtr_surface));
        if (!axtr_valid(model->grid))
            return false;
        surface = std::move(model);
        return true;
    }

    PackedFloat64Array steps(const PackedFloat64Array &state, int64_t count) const {
        PackedFloat64Array samples;
        if (!surface || (state.size() != 11 && state.size() != AXTR_LEN) || count < 1 || count > 100000)
            return samples;
        axtr_state current{};
        std::copy_n(state.ptr(), 11, current);
        // Bound a synchronous call from the scene thread.
        if (!(current[AXTR_STEPS] * count <= 2000000))
            return samples;
        auto rows = std::make_unique<axtr_state[]>(count);
        if (axtr_run(surface->grid, current, count, rows.get()))
            return samples;
        if (samples.resize(count * AXTR_LEN) != OK)
            return {};
        std::memcpy(samples.ptrw(), rows.get(), count * sizeof(axtr_state));
        return samples;
    }
};

void setup(ModuleInitializationLevel level) {
    if (level == MODULE_INITIALIZATION_LEVEL_SCENE)
        GDREGISTER_CLASS(AxiomTriad);
}
void cleanup(ModuleInitializationLevel) {}
} // namespace

extern "C" GDExtensionBool GDE_EXPORT axiom_triad_init(GDExtensionInterfaceGetProcAddress get_proc,
                                                          GDExtensionClassLibraryPtr library,
                                                          GDExtensionInitialization *init) {
    GDExtensionBinding::InitObject b(get_proc, library, init);
    b.register_initializer(setup);
    b.register_terminator(cleanup);
    b.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
    return b.init();
}
