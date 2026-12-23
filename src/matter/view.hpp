#pragma once
#include "../render.h"
#include "axiom.h"
#include <QPointF>
#include <QQuaternion>
#include <QSize>
#include <QByteArray>
#include <QColor>
#include <memory>

namespace matter {
using Handle = std::unique_ptr<ax_world, decltype(&ax_destroy)>;
inline void check(int status) {
    if (status != AX_OK)
        throw std::runtime_error(ax_error());
}
inline Handle make(const ax_config &c) {
    Handle result(ax_create(&c), ax_destroy);
    if (!result)
        throw std::runtime_error(ax_error());
    return result;
}
inline Handle empty() {
    ax_config c{};
    check(ax_defaults(AX_ARGON, AX_EMPTY, 0, &c));
    return make(c);
}
inline QByteArray save(ax_world *w) {
    QByteArray bytes(qsizetype(ax_save_size(w)), Qt::Uninitialized);
    check(ax_save(w, bytes.data(), size_t(bytes.size())));
    return bytes;
}
inline void restore(ax_world *w, const QByteArray &b) {
    check(ax_restore(w, b.constData(), size_t(b.size())));
}
inline QVector3D vec(ax_vec a) {
    return {float(a.x), float(a.y), float(a.z)};
}
inline ax_vec vec(QVector3D a) {
    return {a.x(), a.y(), a.z()};
}
struct Snapshot {
    ax_config c{};
    ax_stats s{};
    ax_properties m{};
    std::vector<ax_body> bodies;
    std::vector<ax_hpair> pairs;
    void read(ax_world *);
};
enum ViewMode { Atoms, Contacts, Surface, Probability };
enum ColorMode { Element, Order, Speed, Molecule };
struct Lens {
    float yaw = 23, pitch = 14, zoom = 1, cut = 1, radii = 1;
    QPointF pan;
    QVector3D center;
    int mode = Atoms, color = Element;
    bool chamber = true;
    int selected = -1;
    float scale = 1, extent = 0;
    QQuaternion rotation;
    QPointF origin;
    void set(QSize size, const Snapshot &data);
    QVector3D project(QVector3D p) const;
    QVector3D unproject(QPointF p, float z = 0) const;
    float projectedRadius(const Snapshot &data) const;
    int pick(const Snapshot &data, QPointF p, float slop = 6) const;
    void fit(const Snapshot &data, float amount = .69);
};
struct View {
    Renderer gpu{true};
    std::vector<Ball> primitives;
    std::vector<float> grid;
    QImage draw(QSize size, Lens lens, const Snapshot &snap);

  private:
    void assemble(QSize size, const Lens &lens, const Snapshot &data);
};
} // namespace matter
