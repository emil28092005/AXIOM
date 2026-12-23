#include "window.hpp"
#include "style.hpp"
#include <QFontMetrics>
#include <algorithm>
namespace matter {
void Window::rule(int x, int y, int u, int v, QColor c, float width) {
    p->setPen(QPen(c, width, Qt::SolidLine, Qt::RoundCap));
    p->drawLine(QPointF(x + .5, y + .5), QPointF(u + .5, v + .5));
}
void Window::dot(int x, int y, float r, QColor c) {
    p->setPen(Qt::NoPen);
    p->setBrush(c);
    p->drawEllipse(QPointF(x, y), r, r);
}
void Window::box(QRect r, QColor c, int radius, QColor out) {
    p->setPen(out.alpha() ? QPen(out) : QPen(Qt::NoPen));
    p->setBrush(c);
    p->drawRoundedRect(QRectF(r).adjusted(.5, .5, -.5, -.5), radius, radius);
}
void Window::text(QRect r, QString str, int size, QColor c, int weight, int align, bool mono) {
    p->setFont(typeface(size, weight, mono));
    p->setPen(c);
    QFontMetrics fm(p->font());
    if (fm.horizontalAdvance(str) > r.width())
        str = fm.elidedText(str, Qt::ElideRight, r.width());
    p->drawText(r, align | Qt::TextSingleLine, str);
}
void Window::label(int x, int cy, QString s, int size, QColor c, int w, int span) {
    text({x, cy - size - 3, span ? span : width() - x, 2 * size + 6}, s, size, c, w);
}
void Window::right(int x, int cy, QString s, int size, QColor c, int w, int span) {
    text({x - span, cy - size - 3, span, 2 * size + 6}, s, size, c, w, Qt::AlignRight | Qt::AlignVCenter);
}
void Window::body(QRect r, QString str, int size, QColor c, int weight) {
    p->setFont(typeface(size, weight));
    p->setPen(c);
    p->drawText(r, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, str);
}
void Window::icon(int x, int y, QString name, QColor c, int size) {
    p->save();
    p->translate(x, y);
    p->scale(size / 20., size / 20.);
    p->setPen(QPen(c, 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->setBrush(Qt::NoBrush);
    auto l = [&](int a, int b, int x, int y) { p->drawLine(a, b, x, y); };
    auto arc = [&](int a, int b, int r, int t, int sweep) {
        p->drawArc(a - r, b - r, 2 * r, 2 * r, t * 16, sweep * 16);
    };
    auto circ = [&](int a, int b, int r) { p->drawEllipse(QPointF(a, b), r, r); };
    auto triangle = [&](int offset) {
        p->setBrush(c);
        p->drawPolygon(QPolygonF{{-4. + offset, -6}, {6. + offset, 0}, {-4. + offset, 6}});
    };
    if (name == "atom") {
        for (int i = 0; i < 3; i++) {
            p->drawEllipse(QRectF(-10, -3.9, 20, 7.8));
            p->rotate(60);
        }
        p->setBrush(c);
        circ(0, 0, 1.5);
    } else if (name == "play")
        triangle(0);
    else if (name == "next") {
        triangle(-2);
        l(7, -7, 7, 7);
    } else if (name == "pause") {
        p->setPen(QPen(c, 3.8, Qt::SolidLine, Qt::RoundCap));
        l(-4, -6, -4, 6);
        l(4, -6, 4, 6);
    } else if (name == "reset" || name == "replay") {
        arc(0, 0, 7, 143, -301);
        l(-8, -8, -8, -3);
        l(-8, -3, -3, -3);
        if (name == "replay") {
            p->scale(.5, .5);
            triangle(0);
        }
    } else if (name == "add") {
        l(-6, 0, 6, 0);
        l(0, -6, 0, 6);
    } else if (name == "remove")
        l(-6, 0, 6, 0);
    else if (name == "more") {
        p->setBrush(c);
        for (int i = -6; i <= 6; i += 6)
            circ(i, 0, 1);
    } else if (name == "down") {
        l(-4, -2, 0, 2);
        l(0, 2, 4, -2);
    } else if (name == "aim") {
        circ(0, 0, 6);
        for (int i = 0; i < 4; i++) {
            l(5, 0, 9, 0);
            p->rotate(90);
        }
        p->setBrush(c);
        circ(0, 0, 1);
    } else if (name == "rotate") {
        arc(0, 0, 8, 90, 280);
        l(-1, -5, 2, -8);
        l(2, -8, -1, -10);
        circ(0, 0, 3);
    } else if (name == "eye") {
        QPainterPath a;
        a.moveTo(-9, 0);
        a.quadTo(0, -12, 9, 0);
        a.quadTo(0, 12, -9, 0);
        p->drawPath(a);
        circ(0, 0, 2);
    } else if (name == "cursor")
        p->drawPolygon(QPolygonF{{-7, -8}, {7, -2}, {1, 0}, {5, 6}, {2, 8}, {-2, 2}, {-5, 7}});
    else if (name == "cold") {
        for (int i = 0; i < 6; i++) {
            l(0, 0, 9, 0);
            l(5, 0, 7, 2);
            l(5, 0, 7, -2);
            p->rotate(60);
        }
    } else if (name == "fire") {
        QPainterPath a;
        a.moveTo(-6, 3);
        a.cubicTo(-6, -1, -1, -3, -2, -9);
        a.cubicTo(1, -8, 3, -4, 3, -2);
        a.lineTo(5, -4);
        a.cubicTo(13, 9, -4, 13, -6, 3);
        p->drawPath(a);
        l(-1, 6, 0, 2);
        l(0, 2, 2, 6);
    } else if (name == "push") {
        l(-6, -5, 4, -5);
        l(-8, 0, 9, 0);
        l(5, -4, 9, 0);
        l(5, 4, 9, 0);
        l(-6, 5, 0, 5);
    } else if (name == "slice") {
        p->drawPolygon(QPolygonF{{-8, 1}, {0, -4}, {8, 1}, {0, 6}});
        l(-5, -4, 0, -8);
        l(0, -8, 5, -4);
    } else if (name == "camera") {
        p->drawRoundedRect(QRectF(-9, -5, 18, 12), 2, 2);
        circ(0, 1, 3);
        l(-3, -8, 3, -8);
    } else if (name == "inspect") {
        circ(-1, -1, 6);
        l(4, 4, 8, 8);
    } else if (name == "check") {
        l(-7, 0, -2, 5);
        l(-2, 5, 7, -5);
    }
    p->restore();
}
void Window::hit(QRect r, Action a, QString hint, QString tag) {
    controls.push_back({r, std::move(a), hint, tag});
}
void Window::button(QRect r, QString title, Action action, bool on, QString tip, QString tag, QString glyph,
                    bool primary, int px) {
    bool hot = r.contains(mouse);
    bool available = bool(action);
    QColor fill = primary ? accent : (on ? active : tile);
    if (!available)
        fill = bg;
    if (hot && available)
        fill = fill.lighter(118);
    QColor stroke = primary ? Qt::transparent : (on ? QColor("#34766f") : border);
    if (hot && !primary && available)
        stroke = on ? accent : soft;
    box(r, fill, 8, stroke);
    QColor color = primary ? QColor("#062521") : (on ? accent : ink);
    if (!available)
        color = soft;
    auto inner = r.adjusted(6, 0, -6, 0);
    if (!glyph.isEmpty()) {
        int x = r.center().x() + 1;
        if (!title.isEmpty()) {
            int w = QFontMetrics(typeface(px, 600)).horizontalAdvance(title);
            x = std::max(r.x() + 14, x - (w + 5) / 2);
            inner.setLeft(x + 14);
        }
        icon(x, r.center().y() + 1, glyph, color, 18);
    }
    if (!title.isEmpty())
        text(inner, title, px, color, 600,
             glyph.isEmpty() ? int(Qt::AlignCenter) : int(Qt::AlignLeft | Qt::AlignVCenter));
    hit(r, action, tip, tag);
}
void Window::slider(QRect &bar, QRect rect, double t, QColor color, Drag d, QString hint) {
    bar = rect;
    int y = bar.center().y(), x = bar.x() + int((bar.width() - 1) * std::clamp(t, 0., 1.));
    rule(bar.left(), y, bar.right(), y, border.lighter(130), 4);
    rule(bar.left(), y, x, y, color, 4);
    dot(x, y, 7, color);
    dot(x, y, 2.5, panel);
    hit(
        bar.adjusted(-5, -2, 5, 2),
        [this, d] {
            drag = d;
            dragTo(mouse);
        },
        hint);
}
void Window::row(QRect area, int y, QString key, QString value, QColor color) {
    label(area.left(), y, key, 13, dim, 450, int(area.width() * .57));
    right(area.right(), y, value, 14, color, 600, int(area.width() * .5));
}
} // namespace matter
