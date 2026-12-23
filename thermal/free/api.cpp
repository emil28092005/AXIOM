#include "session.hpp"
#include <cstdio>

struct axvc_world {
    std::unique_ptr<vacuum::Session> session;
};
namespace {
using namespace vacuum;
thread_local char failure[384];
template <class F> int protect(F f) noexcept {
    failure[0] = 0;
    try {
        f();
        return 0;
    } catch (const std::exception &error) {
        std::snprintf(failure, sizeof failure, "%s", error.what());
    } catch (...) {
        std::snprintf(failure, sizeof failure, "Unexpected vacuum error");
    }
    return -1;
}
const Session &view(const axvc_world *w) {
    require(w && w->session, "No active world");
    return *w->session;
}
} // namespace
extern "C" {
axvc_world *axvc_open(const char *folder, const axvc_plan *plan) {
    axvc_world *w = nullptr;
    protect([&] {
        require(folder && *folder, "Supply the directory of a source experiment");
        State initial;
        auto d = origin(folder, plan, initial);
        w = new axvc_world{std::make_unique<Session>(d, initial)};
    });
    return w;
}
axvc_world *axvc_restore(const char *file) {
    axvc_world *w = nullptr;
    protect([&] {
        require(file && *file, "Supply an AXU file");
        w = new axvc_world{Session::read(file)};
    });
    return w;
}
void axvc_close(axvc_world *w) { delete w; }
const char *axvc_error(void) { return failure; }

int axvc_describe(const axvc_world *w, axvc_info *out) {
    return protect([&] {
        require(out, "Missing info buffer");
        *out = view(w).info;
    });
}
int axvc_read(const axvc_world *w, int frame, axvc_frame *out) {
    return protect([&] {
        const auto &data = view(w).frames;
        require(out && frame >= -1 && frame < int(data.size()), "Unknown vacuum frame");
        *out = frame == -1 ? data.back() : data[frame];
    });
}
int axvc_event(const axvc_world *w, int hit, axvc_hit *out) {
    return protect([&] {
        const auto &data = view(w).events;
        require(out && hit >= 0 && hit < int(data.size()), "Unknown impulse");
        *out = data[hit].hit;
    });
}
int axvc_kick(axvc_world *w, int i, axvc_vec delta) {
    return protect([&] {
        view(w);
        w->session->kick(i, delta);
    });
}
int axvc_advance(axvc_world *w, int fs) {
    return protect([&] {
        auto &s = view(w);
        const int from = int(s.info.elapsed_fs);
        try {
            w->session->advance(fs);
        } catch (...) {
            w->session->trim(from, false);
            throw;
        }
    });
}
int axvc_trim(axvc_world *w, int fs, int remove) {
    return protect([&] {
        view(w);
        w->session->trim(fs, remove != 0);
    });
}
int axvc_save(const axvc_world *w, const char *file) {
    return protect([&] {
        require(file && *file, "Supply an output path");
        view(w).write(file);
    });
}
int axvc_replay(const axvc_world *w) { return protect([&] { view(w).replay(); }); }
int axvc_pair(const axvc_world *w, double r, double *value, double *derivative) {
    return protect([&] {
        require(value && derivative && derivative != value && between(r, 0., 1.e7), "Invalid pair request");
        double g;
        *value = view(w).kernel->pair(r * r, g);
        *derivative = g * r;
    });
}
} // extern "C"
