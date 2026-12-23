#include "session.hpp"
#include <cstdio>

struct axrp_world {
    std::unique_ptr<response::Session> session;
    bool interrupted = false;
};
namespace {
using namespace response;
thread_local char failure[384];
template <class F> int protect(F f) noexcept {
    failure[0] = '\0';
    try {
        f();
        return 0;
    } catch (const std::exception &error) {
        std::snprintf(failure, sizeof failure, "%s", error.what());
    } catch (...) {
        std::snprintf(failure, sizeof failure, "Unexpected dynamics error");
    }
    return -1;
}
const Session &view(const axrp_world *w) {
    require(w && w->session && !w->interrupted, "No active world. Reset if interrupted");
    return *w->session;
}
} // namespace
extern "C" {
axrp_world *axrp_open(const char *file, uint64_t seed, int sub, int threads) {
    axrp_world *w = nullptr;
    protect([&] {
        parameters(seed, sub, threads);
        require(file && *file, "Supply an input file");
        auto input = Source::read(file);
        auto state = std::make_unique<Session>(std::move(input), ancestry(file), seed, sub, threads);
        w = new axrp_world{std::move(state)};
    });
    return w;
}
axrp_world *axrp_restore(const char *file, int threads) {
    axrp_world *w = nullptr;
    protect([&] {
        require(file && *file, "Supply a recording");
        auto state = Session::read(file, threads);
        w = new axrp_world{std::move(state)};
    });
    return w;
}
void axrp_close(axrp_world *w) {
    delete w;
}
const char *axrp_error(void) {
    return failure;
}
int axrp_describe(const axrp_world *w, axrp_info *out) {
    return protect([&] {
        require(out, "Missing info buffer");
        *out = view(w).info;
    });
}
int axrp_read(const axrp_world *w, int index, axrp_frame *out) {
    return protect([&] {
        auto &t = view(w).record;
        require(out && index >= -1 && index < int(t.size()), "Unknown response frame");
        *out = index == -1 ? t.back() : t[index];
    });
}
int axrp_event(const axrp_world *w, int index, axrp_impulse *out) {
    return protect([&] {
        auto &v = view(w).hits;
        require(out && index >= 0 && index < int(v.size()), "Unknown event");
        *out = v[index];
    });
}
int axrp_plane(const axrp_world *w, int arm, int slice, axrp_vec *r, axrp_vec *v) {
    return protect([&] {
        auto &e = *view(w).engine;
        require(r && v && r != v && arm >= 0 && arm < 2 && slice >= 1 && slice <= e.p,
                "Invalid path request");
        for (int i = 0; i < AXRP_N; i++) {
            r[i] = external(e.pair[arm].r[slice - 1][i]);
            v[i] = external(e.pair[arm].v[slice - 1][i]);
        }
    });
}
int axrp_kick(axrp_world *w, int molecule, axrp_vec delta) {
    return protect([&] {
        view(w);
        w->session->kick(molecule, internal(delta));
    });
}
int axrp_advance(axrp_world *w, int fs) {
    return protect([&] {
        auto &s = view(w);
        require(fs > 0 && fs <= AXRP_MAX_FS - int(s.info.elapsed_fs), "Choose 1..remaining fs");
        w->interrupted = true;
        w->session->advance(fs);
        w->interrupted = false;
    });
}
int axrp_reset(axrp_world *w, uint64_t seed, int sub) {
    return protect([&] {
        require(w && w->session, "No active world");
        w->session->reset(seed, sub, w->session->engine->workers.size);
        w->interrupted = false;
    });
}
int axrp_save(const axrp_world *w, const char *path) {
    return protect([&] {
        require(path && *path, "Choose a new file");
        view(w).write(path);
    });
}
}
