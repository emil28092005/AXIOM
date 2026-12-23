#include "window.hpp"
#include "style.hpp"
#include <QApplication>
#include <QLineF>
#include <QToolTip>
#include <cmath>

namespace matter {
void Window::layout() {
    side = std::clamp(int(width() * .27), 334, 386);
    bottom = std::clamp(int(height() * .17), 124, 164);
    view = {0, top, width() - side, height() - top - bottom};
    lens.set(view.size(), now);
}
void Window::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    p = &painter;
    try {
        drawApp();
    } catch (const std::exception &e) {
        fatal = QString::fromUtf8(e.what());
        playing = replaying = false;
    }
    if (!fatal.isEmpty()) {
        p->fillRect(rect(), bg);
        body(rect().adjusted(40, 40, -40, -40), "Ошибка отображения · " + fatal, 16, rose);
    }
    p = nullptr;
}
void Window::drawApp() {
    controls.clear();
    layout();
    p->fillRect(rect(), bg);
    if (solid.visible || ground.visible || origin.visible) {
        if (solid.visible)
            drawSolid();
        else if (ground.visible)
            drawGround();
        else
            drawOrigin();
        if (!caption.isEmpty()) {
            p->fillRect(0, 0, width(), top - 1, panel);
            label(23, top / 2, chapter, 14, accent, 700, 245);
            label(282, top / 2, caption, 20, ink, 600, width() - 301);
        }
        if (!notice.isEmpty())
            drawToast();
        return;
    }
    drawScene();
    drawPanel();
    drawPlot();
    drawHeader();
    if (!caption.isEmpty()) {
        QRect r(view.x() + 21, view.bottom() - 111, view.width() - 42, 96);
        box(r, QColor("#0d1b2b"), 12, border);
        label(r.x() + 22, r.y() + 24, chapter, 13, accent, 700);
        label(r.x() + 22, r.y() + 60, caption, 20, ink, 600, r.width() - 44);
    }
    if (!notice.isEmpty() && !help)
        drawToast();
    if (help)
        drawHelp();
}
void Window::drawHeader() {
    p->fillRect(0, 0, width(), top, panel);
    icon(38, 31, "atom", accent, 33);
    label(67, 30, "AXIOM", 21, ink, 750);
    rule(158, 18, 158, 43, border);
    button({178, 13, 103, 36}, "Материя", [this] { setTab(0); }, true, "Состояние вещества", "matter");
    button(
        {288, 13, 139, 36}, "Лаборатория", [this] { jump(); }, false,
        "Атом H, водород, колебания и мастерская   [5]", "lab");
    button(
        {434, 13, 116, 36}, "p⁺  +  e⁻   →   H", [this] { startOrigin(); }, false,
        "Образование водорода   [0]", "origin");
    int right = width() - 20;
    button(
        {right - 38, 13, 38, 36}, "?", [this] { toggleHelp(); }, false, "Управление и границы моделей   [F1]",
        "help", {}, false, 16);
    button(
        {right - 141, 13, 95, 36}, "Файл  ▾", [this, right] { fileMenu({right - 141, 53}); }, false,
        "Запись, открытие, снимок и экспорт данных", "file");
    button(
        {right - 252, 13, 103, 36}, "Опыты  ▾", [this, right] { presets({right - 252, 53}); }, false,
        "Записи расчётов и игры   [E]", "presets");
    button(
        {right - 402, 13, 142, 36}, "Новая сцена", [this] { newScene(); }, false,
        "Выберите вещество и начальные условия   [N]", "new", "add");
    if (width() >= 1110)
        button(
            {557, 13, 121, 36}, "Весь опыт", [this] { startJourney(); }, false,
            "От протонов и электронов до образца из 32 H₂   [J]", "full-journey", "play");
    if (right - 402 > 863) {
        bool running = playing || replaying;
        QColor c = running ? accent : soft;
        QString status = playing                           ? "Идёт расчёт"
                         : replaying                       ? "Повтор"
                         : sim.film.index + 1 < sim.size() ? "Запись  ·  пауза"
                                                           : "Пауза";
        if (!caption.isEmpty()) {
            status = "Демонстрация";
            c = accent;
        }
        if (origin.sequence) {
            status = s.steps < 15500 ? "Охлаждение" : "Изоляция";
            c = accent;
        }
        dot(right - 569, 31, 4, c);
        label(right - 555, 31, status, 13, c, 550, 142);
    }
    rule(0, top - 1, width(), top - 1, border);
}
void Window::drawBox() {
    if (!lens.chamber || lens.zoom > 1.82)
        return;
    const auto at = [&](int i) {
        float h = float(c.box * .5);
        auto a = lens.project(QVector3D((i & 1) ? h : -h, (i & 2) ? h : -h, (i & 4) ? h : -h));
        a.setY(a.y() + view.y());
        return a;
    };
    float alpha = std::clamp((1.8f - lens.zoom) * 2.f, .18f, 1.f);
    for (int i = 0; i < 8; i++) {
        auto a = at(i);
        for (int j : {1, 2, 4})
            if (!(i & j)) {
                auto b = at(i | j);
                bool face = a.z() + b.z() > 0;
                QPen pen(opacity(soft, int((face ? 89 : 57) * alpha)), 1.);
                if (!face)
                    pen.setDashPattern({4., 5.});
                p->setPen(pen);
                p->drawLine(a.toPointF(), b.toPointF());
                auto d = b.toPointF() - a.toPointF();
                auto unit = d / std::max(1., std::hypot(d.x(), d.y()));
                p->setPen(QPen(opacity(dim, int(alpha * 142)), 1.3));
                p->drawLine(a.toPointF(), a.toPointF() + unit * 10);
                p->drawLine(b.toPointF(), b.toPointF() - unit * 10);
            }
    }
}
void Window::drawAxes() {
    int y = view.bottom() - 39;
    if (showAxes && view.width() > 810) {
        int x = view.right() - 49, yy = y - 7;
        for (int j = 0; j < 3; j++) {
            QVector3D d;
            d[j] = 1;
            d = lens.rotation.rotatedVector(d);
            QColor color = std::array<QColor, 3>{rose, accent, blue}[j];
            rule(x, yy, x + qRound(d.x() * 25), yy - qRound(d.y() * 25), color, 1.8);
            text({x + qRound(d.x() * 34) - 9, yy - qRound(d.y() * 34) - 10, 18, 20}, QString("XYZ").mid(j, 1),
                 11, color, 650, Qt::AlignCenter);
        }
        dot(x, yy, 3, ink);
    }
    double aim = std::min(106., view.width() * .127);
    double dec = std::pow(10., std::floor(std::log10(aim / lens.scale)));
    double length = dec;
    for (double multiple : {1., 2., 5., 10.})
        if (dec * multiple * lens.scale <= aim)
            length = dec * multiple;
    int x = 22, end = x + qRound(length * lens.scale);
    rule(x, y + 12, end, y + 12, dim, 1.5);
    for (int k : {x, end})
        rule(k, y + 8, k, y + 16, dim, 1.5);
    label(x, y - 5, fmt(length, length < .1 ? 2 : length < 1 ? 1 : 0) + " Å", 13, ink, 600);
}
void Window::drawScene() {
    if (dirty || cache.isNull()) {
        double factor = display.gpu.software
                            ? ((playing || replaying || spinning || drag != None) ? .58 : .95)
                            : (!playing && !replaying && !spinning && drag == None ? 1.5 : 1.);
        factor = std::min(factor, 3060. / std::max(view.width(), view.height()));
        QSize size = view.size() * factor;
        cache = display.draw(size, lens, now);
        dirty = false;
    }
    p->save();
    p->setClipRect(view);
    p->drawImage(view, cache);
    drawBox();
    if (showVelocity || showTags || lens.selected > 0 || light()) {
        auto point = [&](const ax_body &b) {
            return lens.project(vec(b.position)).toPointF() + view.topLeft();
        };
        // Keep short hydrogen bonds visible. Centre a tag above its site if
        // there is room, otherwise move around it and draw a leader.
        QVector<QRect> occupied{{0, top, view.width() / 2, 80},
                                {view.width() - 367, top, 367, 96},
                                {0, view.bottom() - 65, view.width(), 65}};
        if (!caption.isEmpty())
            occupied.push_back({0, view.bottom() - 112, view.width(), 112});
        if (showTags && s.count <= 96) {
            int d = qCeil(lens.projectedRadius(now));
            for (auto &site : now.bodies) {
                if (lens.cut < .999f && lens.project(vec(site.position)).z() > lens.extent * lens.cut)
                    continue;
                auto xy = point(site).toPoint();
                occupied.push_back({xy.x() - d, xy.y() - d, 2 * d, 2 * d});
            }
        }
        for (auto &b : now.bodies) {
            if (lens.cut < .999f && lens.project(vec(b.position)).z() > lens.extent * lens.cut)
                continue;
            auto at = point(b);
            if (showVelocity) {
                auto vv = lens.rotation.rotatedVector(vec(b.velocity));
                double thermal =
                    std::sqrt(std::max(s.temperature, 1.) * 8.617333262145e-5 / (c.mass * 103.64269653));
                auto d = QPointF(vv.x(), -vv.y()) * std::clamp(16. / thermal, 50., 300000.);
                p->setPen(QPen(opacity(accent, 180), 1.35));
                p->drawLine(at, at + d);
                dot(qRound(at.x() + d.x()), qRound(at.y() + d.y()), 2, accent);
            }
            if ((light() && showTags) || int(b.id) == lens.selected || (showTags && s.count <= 96)) {
                bool chosen = int(b.id) == lens.selected;
                int y = qRound(at.y() - lens.projectedRadius(now)) - 18;
                int x = qRound(at.x());
                QString str = species(true) + " " + QString::number(b.id);
                int w = QFontMetrics(typeface(12, 600)).horizontalAdvance(str) + 16;
                QRect r(x - w / 2, y - 12, w, 24);
                auto clear = [&](QRect candidate) {
                    return view.contains(candidate) &&
                           std::none_of(occupied.begin(), occupied.end(), [candidate](QRect old) {
                               return candidate.adjusted(-2, -2, 2, 2).intersects(old);
                           });
                };
                if (!clear(r)) {
                    int d = qCeil(lens.projectedRadius(now));
                    bool found = false;
                    for (int v : {0, 25, 48}) {
                        for (auto dir : std::array<QPoint, 8>{
                                 {{0, -1}, {0, 1}, {1, 0}, {-1, 0}, {1, -1}, {-1, -1}, {1, 1}, {-1, 1}}}) {
                            r.moveCenter(at.toPoint() +
                                         QPoint(dir.x() * (d + w / 2 + 6 + v), dir.y() * (d + 18 + v)));
                            if (clear(r)) {
                                found = true;
                                break;
                            }
                        }
                        if (found)
                            break;
                    }
                    if (!found) {
                        if (!chosen)
                            continue;
                        r.moveCenter({x, y});
                    }
                    QPointF delta = r.center() - at;
                    QPointF start = at + delta * (d / std::max(1., std::hypot(delta.x(), delta.y())));
                    p->setPen(QPen(opacity(chosen ? gold : dim, 190), 1.2));
                    p->drawLine(start, QPointF(r.center()));
                }
                occupied.push_back(r);
                box(r, opacity(panel, 236), 6, chosen ? gold : border);
                text(r, str, 12, chosen ? gold : ink, 600, Qt::AlignCenter);
                if (chosen) {
                    p->setPen(QPen(opacity(gold, 210), 1.5));
                    p->setBrush(Qt::NoBrush);
                    float radius = lens.projectedRadius(now) + 3;
                    p->drawEllipse(at, radius, radius);
                }
            }
        }
    }
    if (tool != -1 && view.contains(mouse) && !game.active() && mouse.y() > view.top() + 92 &&
        mouse.y() < view.bottom() - 64) {
        auto xyz = brushPoint(mouse);
        float px = radius * m.spacing * lens.scale;
        QColor col = tool == AX_HEAT || tool == AX_ERASE ? rose : tool == AX_COOL ? blue : accent;
        auto at = lens.project(xyz).toPointF() + view.topLeft();
        p->setBrush(opacity(col, 17));
        p->setPen(QPen(opacity(col, 194), 1.25, Qt::DashLine));
        p->drawEllipse(at, px, px);
        dot(at.x(), at.y(), 2, col);
    }
    int w = view.width();
    int x = w - 357;
    QString sceneName = sim.film.name;
    int titleW = x - 30;
    label(22, top + 32, sceneName, 20, ink, 650, titleW);
    QString subtitle = QString("%1  ·  %2 %3").arg(model()).arg(s.count).arg(units(s.count));
    label(22, top + 60, subtitle, 13, dim, 500, titleW);
    for (int i = 0; i < 3; i++) {
        int dx = std::array{0, 105, 213}[i], length = i == 2 ? 123 : 99 + i * 3;
        button(
            {x + dx, top + 18, length, 33}, QStringList{"Частицы", "Связи", "Поверхность"}[i],
            [this, i] { changeMode(i); }, lens.mode == i,
            QStringList{"Показать частицы   [1]",
                        light() ? "Короткие пары с преобладанием синглета   [2]"
                                : "Ближние контакты, линии не задают силу   [2]",
                        "Изоповерхность сглаженной плотности центров частиц   [3]"}[i],
            "view" + QString::number(i));
    }
    int xx = w - 21;
    button(
        {xx - 132, top + 58, 132, 31}, QStringList{"Вещество  ▾", "Порядок  ▾", "Скорость  ▾"}[lens.color],
        [this, xx] { colorsMenu({xx - 132, top + 90}); }, false, "Цвет частиц   [C]", "palette");
    button(
        {xx - 170, top + 58, 32, 31}, "", [this] { toggleSlice(); }, lens.cut < .999,
        "Срез вдоль луча зрения   [X]", "slice", "slice");
    button(
        {xx - 208, top + 58, 32, 31}, "",
        [this] {
            spinning = !spinning;
            refresh();
        },
        spinning, "Вращать камеру   [R]", "rotate", "rotate");
    button(
        {xx - 246, top + 58, 32, 31}, "", [this] { focus(); }, autoFocus,
        "Центрировать на веществе или показать весь бокс   [F]", "fit", "aim");
    if (lens.cut < .999) {
        QRect r(xx - 246, top + 96, 246, 35);
        box(r, opacity(panel, 235), 7, border);
        label(r.x() + 10, r.center().y(), "Срез", 12, dim);
        slider(cutSlider, {r.x() + 63, r.y() + 5, 168, 24}, (lens.cut + .7) / 1.4, accent, Cut,
               "Переместить плоскость среза");
    }
    drawAxes();
    drawToolbox();
    p->restore();
}
void Window::drawToolbox() {
    if (game.active()) {
        QString t = "Задача " + QString::number(game.index + 1) + "   ·   " + Mission::title(game.index);
        int w = std::min(view.width() - 230, QFontMetrics(typeface(14, 600)).horizontalAdvance(t) + 44);
        button(
            {(view.width() - w) / 2, view.bottom() - 56, w, 35}, t, [this] { setTab(2); }, true,
            "Открыть задачи", "show-task");
        return;
    }
    bool small = view.width() < 855;
    int gap = 5, w = small ? 47 : 99, h = 36;
    int total = 4 * w + 4 * gap + (small ? 105 : 108);
    int left = (view.width() - total) / 2, y = view.bottom() - 57;
    box({left - 7, y - 7, total + 14, h + 14}, QColor(12, 22, 34, 225), 12, border);
    for (int i = 0; i < 4; i++) {
        int t = i - 1;
        QString title = QStringList{"Обзор", "Нагрев", "Холод", "Толчок"}[i];
        button(
            {left + i * (w + gap), y, w, h}, small ? QString() : title, [this, t] { setTool(t); }, tool == t,
            QStringList{"Выбор и вращение камеры   [Esc]", "Добавить локальное тепловое движение",
                        "Уменьшить локальное тепловое движение",
                        "Проведите по частицам в направлении толчка"}[i],
            "tool" + QString::number(t), QStringList{"cursor", "fire", "cold", "push"}[i]);
    }
    int end = left + 4 * (w + gap);
    button(
        {end, y, small ? 105 : 108, h}, tool > 2 ? toolLabel(tool) + " ▾" : "Ещё  ▾",
        [this, end, y] { toolsMenu({end, y}); }, tool > 2, "Добавить, стереть, притянуть или оттолкнуть",
        "tools", {}, false, 12);
    if (tool != -1) {
        int ww = std::min(414, view.width() - 125);
        int x = (view.width() - ww) / 2;
        QRect r(x, y - 48, ww, 34);
        box(r, opacity(panel, 233), 8, border);
        QString message = QString("%1   ·   r = %2 Å   ·   %3 %")
                              .arg(toolLabel(tool))
                              .arg(fmt(radius * m.spacing))
                              .arg(qRound(strength * 100));
        label(x + 12, r.center().y(), message, 12, dim, 550, ww - 125);
        button(
            {r.right() - 104, r.y() + 3, 101, 28}, "Настроить", [this] { configureBrush(); }, false,
            "Размер, глубина и сила кисти", "brush", {}, false, 12);
    }
}
} // namespace matter
