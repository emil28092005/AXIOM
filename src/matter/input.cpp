#include "window.hpp"
#include <QApplication>
#include <QHelpEvent>
#include <QToolTip>
#include <algorithm>
#include <cmath>

namespace matter {
QVector3D Window::brushPoint(QPoint pos) const {
    auto pt = pos - view.topLeft();
    float z = pickZ;
    if (drag != Brush) {
        int id = lens.pick(now, pt);
        z = 0;
        for (auto &b : now.bodies)
            if (int(b.id) == id)
                z = lens.project(vec(b.position)).z();
    }
    auto v = lens.unproject(pt, z + float(depth) * lens.extent);
    float h = float(c.box * .499999);
    for (int k = 0; k < 3; k++)
        v[k] = std::clamp(v[k], -h, h);
    return v;
}
void Window::useBrush(QPoint pos, QPoint d) {
    if (tool < 0 || game.active())
        return;
    if (tool == AX_PUSH && d.manhattanLength() < 2)
        return;
    auto a = brushPoint(pos);
    QVector3D dir = lens.rotation.conjugated().rotatedVector({float(d.x()), float(-d.y()), 0});
    double amount = strength * (tool == AX_HEAT ? .37 * m.maximum : .27 * m.maximum);
    if (tool == AX_PUSH || tool == AX_ATTRACT || tool == AX_REPEL) {
        double thermal =
            std::sqrt(8.617333262145e-5 * std::max(c.temperature, m.room) / (103.64269653 * c.mass));
        amount = std::min(.06, (.35 + 2 * strength) * thermal);
    }
    if (tool == AX_ADD)
        amount = light() ? 1 : std::max(1, qRound(strength * 13));
    if (tool == AX_ERASE)
        amount = 0;
    uint32_t touched = sim.apply({uint32_t(tool), vec(a), vec(dir), radius * m.spacing, amount});
    if (tool == AX_ADD && !touched)
        alert("Нет места. Попробуйте дальше от соседних частиц.");
    if (touched)
        afterStep();
}
void Window::dragTo(QPoint pos) {
    QPoint delta = pos - last;
    auto fraction = [&](QRect r) { return std::clamp((pos.x() - r.x()) / double(r.width() - 1), 0., 1.); };
    if ((pos - press).manhattanLength() > 3)
        moved = true;
    switch (drag) {
    case Orbit:
        if (moved) {
            lens.yaw = std::remainder(lens.yaw + delta.x() * .44f, 360.f);
            lens.pitch = std::clamp(lens.pitch + delta.y() * .42f, -89.5f, 89.5f);
            refresh();
        }
        break;
    case Pan:
        lens.pan += QPointF(delta) / std::min(view.width(), view.height());
        lens.pan.setX(std::clamp(lens.pan.x(), -3., 3.));
        lens.pan.setY(std::clamp(lens.pan.y(), -3., 3.));
        autoFocus = false;
        refresh();
        break;
    case Temperature: {
        double t = fraction(temperatureSlider);
        setTarget(std::round(m.maximum * t * t));
        break;
    }
    case Timeline:
        seek(indexFor(pos.x()));
        break;
    case Brush:
        if (view.contains(pos) && delta.manhattanLength() > 1)
            useBrush(pos, delta);
        break;
    case Size:
        lens.radii = .45f + 1.05f * fraction(sizeSlider);
        refresh();
        break;
    case Cut:
        lens.cut = 1.4f * fraction(cutSlider) - .7f;
        refresh();
        break;
    default:
        break;
    }
    last = pos;
}
void Window::mousePressEvent(QMouseEvent *e) {
    setFocus();
    mouse = e->position().toPoint();
    press = last = mouse;
    moved = false;
    guarded([&] {
        if (e->button() == Qt::LeftButton) {
            for (auto i = controls.crbegin(); i != controls.crend(); ++i)
                if (i->rect.contains(mouse)) {
                    auto fn = i->click;
                    if (fn)
                        fn();
                    update();
                    return;
                }
        }
        if (solid.visible) {
            solid.rotating = (solid.inside || solid.mode != 2) && solid.field.contains(mouse) &&
                             e->button() == Qt::LeftButton;
            return;
        }
        if (ground.visible) {
            ground.rotating = view.contains(mouse) && e->button() == Qt::LeftButton;
            return;
        }
        if (help || origin.visible || !view.contains(mouse))
            return;
        spinning = false;
        if (e->button() == Qt::MiddleButton || (e->button() == Qt::RightButton && tool == -1) ||
            (e->button() == Qt::LeftButton && e->modifiers() & Qt::ControlModifier))
            drag = Pan;
        else if (tool < 0 || e->button() != Qt::LeftButton)
            drag = Orbit;
        else {
            if (replaying)
                stop();
            int id = lens.pick(now, mouse - view.topLeft());
            pickZ = 0;
            for (auto &b : now.bodies)
                if (int(b.id) == id)
                    pickZ = lens.project(vec(b.position)).z();
            drag = Brush;
            useBrush(mouse, {});
        }
        update();
    });
}
void Window::mouseMoveEvent(QMouseEvent *e) {
    mouse = e->position().toPoint();
    guarded([&] {
        if (solid.inside && solid.movingR) {
            dragBond(mouse.x());
            return;
        }
        if (solid.inside && solid.rotating) {
            solid.bondYaw = std::clamp(solid.bondYaw + .008 * (mouse.x() - last.x()), -1.52, 1.52);
            solid.bondPitch =
                std::remainder(solid.bondPitch - .008 * (mouse.y() - last.y()), 6.283185307179586);
            solid.dirty = true;
            last = mouse;
            update();
            return;
        }
        if (solid.rotating) {
            if ((press - mouse).manhattanLength() > 3)
                moved = true;
            solid.yaw = std::remainder(solid.yaw + .48f * (mouse.x() - last.x()), 360.f);
            solid.pitch = std::clamp(solid.pitch + .48f * (mouse.y() - last.y()), -88.f, 88.f);
            solid.dirty = true;
            last = mouse;
            update();
            return;
        }
        if (ground.rotating) {
            ground.yaw = std::remainder(ground.yaw + .48f * (mouse.x() - last.x()), 360.f);
            ground.pitch = std::clamp(ground.pitch + .48f * (mouse.y() - last.y()), -88.f, 88.f);
            ground.dirty = true;
            last = mouse;
            update();
            return;
        }
        if (drag != None) {
            dragTo(mouse);
            return;
        }
        bool hot = false;
        for (auto &b : controls)
            if (b.click && b.rect.contains(mouse)) {
                hot = true;
                break;
            }
        if (hot)
            setCursor(Qt::PointingHandCursor);
        else if (view.contains(mouse) && !help && !origin.visible)
            setCursor(tool == -1 ? Qt::OpenHandCursor : Qt::CrossCursor);
        else
            unsetCursor();
        update();
    });
}
void Window::mouseReleaseEvent(QMouseEvent *e) {
    mouse = e->position().toPoint();
    guarded([&] {
        if (solid.visible) {
            solid.movingR = false;
            if (!solid.inside && solid.rotating && !moved) {
                solid.select = solid.cam.pick(solid.data, mouse - solid.field.topLeft());
                solid.dirty = true;
                update();
            }
            solid.rotating = false;
            return;
        }
        ground.rotating = false;
        if (drag == Orbit && !moved && e->button() == Qt::LeftButton && view.contains(mouse))
            mark(lens.pick(now, mouse - view.topLeft()));
        if (drag != None) {
            drag = None;
            refresh();
        }
    });
}
void Window::wheelEvent(QWheelEvent *e) {
    if (solid.visible) {
        if (solid.inside) {
            changeBondDistance(solid.bondLength + .005 * e->angleDelta().y() / 120.);
            e->accept();
            return;
        }
        if (solid.field.contains(e->position().toPoint()) && solid.mode != 2) {
            solid.zoom =
                std::clamp(float(solid.zoom * std::pow(1.11, e->angleDelta().y() / 120.)), .62f, 2.4f);
            solid.dirty = true;
            update();
            e->accept();
        }
        return;
    }
    if (help || origin.visible || ground.visible)
        return;
    QPoint pos = e->position().toPoint();
    if (!view.contains(pos))
        return;
    double steps = e->angleDelta().y() / 120.;
    if (e->modifiers() & Qt::ShiftModifier)
        radius = std::clamp(radius * std::pow(1.135, steps), .20, 8.);
    else {
        auto pt = pos - view.topLeft();
        auto old = lens.unproject(pt);
        lens.zoom = std::clamp(float(lens.zoom * std::pow(1.12, steps)), .22f, 18.f);
        lens.set(view.size(), now);
        lens.center += old - lens.unproject(pt);
        autoFocus = false;
    }
    refresh();
    e->accept();
}
void Window::leaveEvent(QEvent *e) {
    mouse = {-100, -100};
    QWidget::leaveEvent(e);
    update();
}
bool Window::event(QEvent *e) {
    if (e->type() == QEvent::ToolTip) {
        auto *h = static_cast<QHelpEvent *>(e);
        for (auto &t : controls)
            if (t.rect.contains(h->pos()) && !t.tip.isEmpty()) {
                QToolTip::showText(h->globalPos(), t.tip, this, t.rect);
                return true;
            }
        QToolTip::hideText();
        return true;
    }
    return QWidget::event(e);
}
void Window::keyPressEvent(QKeyEvent *e) {
    guarded([&] {
        auto k = e->key();
        if (solid.inside) {
            if (k == Qt::Key_Escape || k == Qt::Key_Return || k == Qt::Key_Enter)
                leaveBond();
            else if (e->matches(QKeySequence::Save))
                exportBond();
            else if (k == Qt::Key_Left || k == Qt::Key_Right)
                changeBondDistance(solid.bondLength + (k == Qt::Key_Left ? -.005 : .005));
            else if (k == Qt::Key_Space)
                sampleBond();
            else if (k == Qt::Key_S)
                files(6);
            else if (k == Qt::Key_PageUp || k == Qt::Key_PageDown)
                enterBond(1 + (solid.select + (k == Qt::Key_PageUp ? 30 : 32)) % 32);
            return;
        }
        if (solid.visible) {
            if (k == Qt::Key_Return || k == Qt::Key_Enter) {
                enterBond();
                return;
            }
            if (k == Qt::Key_A && e->modifiers() == Qt::NoModifier) {
                if (solid.growth.active())
                    switchSolid();
                else
                    grow();
                return;
            }
            if (k == Qt::Key_P && solid.current + 1 == int(solid.trace.size())) {
                applyPressure(.101325, true);
                return;
            }
            if (k == Qt::Key_M && (e->modifiers() & Qt::ControlModifier)) {
                exportMedium();
                return;
            }
            if (k == Qt::Key_G && (e->modifiers() & Qt::ControlModifier)) {
                exportQuantum(true);
                return;
            }
            if (e->matches(QKeySequence::Save)) {
                exportQuantum();
                return;
            }
            if ((e->modifiers() & Qt::ControlModifier) && k == Qt::Key_D) {
                exportSolid();
                return;
            }
            if ((e->modifiers() & Qt::ControlModifier) && k == Qt::Key_E) {
                exportSolid(true);
                return;
            }
            if (k == Qt::Key_Escape)
                closeSolid();
            if (k == Qt::Key_Space)
                switchSolid();
            if (k == Qt::Key_Left || k == Qt::Key_Right)
                browseSolid(solid.current + (k == Qt::Key_Left ? -1 : 1));
            if (k == Qt::Key_End)
                browseSolid(int(solid.trace.size()) - 1);
            if (k == Qt::Key_Home) {
                journey = 0;
                restartSolid(solid.seed);
            }
            if (k == Qt::Key_U && solid.current + 1 == int(solid.trace.size()) &&
                solid.trace.back().state.beads < 256)
                coolSolid(solid.temperature, true);
            if (k >= Qt::Key_1 && k <= Qt::Key_4) {
                solid.mode = std::array<int, 4>{0, 1, 3, 2}[k - Qt::Key_1];
                solid.dirty = true;
                update();
            }
            if (k == Qt::Key_S)
                files(6);
            return;
        }
        if (ground.visible) {
            if (k == Qt::Key_Escape)
                closeGround();
            if (k == Qt::Key_Space)
                switchGround();
            if (k == Qt::Key_Left || k == Qt::Key_Right)
                poseGround(k == Qt::Key_Left ? -1 : 1);
            if (k == Qt::Key_Home)
                restartGround();
            if (e->matches(QKeySequence::Save)) {
                exportGround();
                return;
            }
            if (k == Qt::Key_S)
                files(6);
            return;
        }
        if (origin.visible) {
            if (k == Qt::Key_Escape)
                closeOrigin();
            if (k == Qt::Key_Space)
                flashOrigin();
            if (k == Qt::Key_Right) {
                origin.playing = false;
                stepOrigin();
            }
            if (k == Qt::Key_Home)
                resetOrigin();
            if (k == Qt::Key_Return && origin.gas.atoms == 8)
                confine();
            if (e->matches(QKeySequence::Save)) {
                exportOrigin();
                return;
            }
            if (k == Qt::Key_S)
                files(6);
            return;
        }
        if (k == Qt::Key_J && !help) {
            startJourney();
            return;
        }
        if (k == Qt::Key_Q && !help && !game.active()) {
            startGround();
            return;
        }
        if (k == Qt::Key_0 && !help) {
            startOrigin();
            return;
        }
        if (k == Qt::Key_F1 || k == Qt::Key_H) {
            toggleHelp();
            return;
        }
        if (k == Qt::Key_Escape) {
            if (help)
                toggleHelp();
            else if (tool != -1)
                setTool(-1);
            else if (lens.selected > 0)
                mark(-1);
            else if (lens.cut < .999f)
                toggleSlice();
            else
                stop();
            return;
        }
        if (help)
            return;
        if (e->matches(QKeySequence::Open)) {
            files(0);
            return;
        }
        if (e->matches(QKeySequence::Save)) {
            files(1);
            return;
        }
        if (e->matches(QKeySequence::New)) {
            newScene();
            return;
        }
        if (k == Qt::Key_Space) {
            if (playing || replaying)
                pause();
            else
                beginLive();
            return;
        }
        if (k >= Qt::Key_1 && k <= Qt::Key_3) {
            changeMode(k - Qt::Key_1);
            return;
        }
        switch (k) {
        case Qt::Key_Right:
            one();
            break;
        case Qt::Key_Left:
            seek(sim.film.index - 1);
            break;
        case Qt::Key_Home:
            reset();
            break;
        case Qt::Key_End:
            seek(sim.size() - 1);
            break;
        case Qt::Key_P:
            replay();
            break;
        case Qt::Key_F:
            focus();
            break;
        case Qt::Key_T:
            setIsolated(c.tau > 0);
            break;
        case Qt::Key_R:
            spinning = !spinning;
            refresh();
            break;
        case Qt::Key_E:
            presets({width() - 275, 53});
            break;
        case Qt::Key_N:
            newScene();
            break;
        case Qt::Key_C:
            lens.color = (lens.color + 1) % 3;
            refresh();
            break;
        case Qt::Key_X:
            toggleSlice();
            break;
        case Qt::Key_B:
            compare();
            break;
        case Qt::Key_G:
            setTab(2);
            break;
        case Qt::Key_5:
            jump();
            break;
        case Qt::Key_Plus:
        case Qt::Key_Equal:
            speed = std::min(4, speed + 1);
            update();
            break;
        case Qt::Key_Minus:
            speed = std::max(0, speed - 1);
            update();
            break;
        case Qt::Key_S:
            files(6);
            break;
        default:
            QWidget::keyPressEvent(e);
        }
    });
}
} // namespace matter
