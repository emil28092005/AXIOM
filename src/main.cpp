#include "engine.h"
#include "matter/window.hpp"
#include "matter/experiment.hpp"
#include "matter/kinetics.hpp"
#include "matter/transfer.hpp"
#include "studio/workshop.h"
#include <QMenu>
#include <QInputDialog>
#include <QFileInfo>
#include <QTemporaryDir>
#include "hydrogen.h"
#include "spectrum.h"
#include <QtWidgets/QApplication>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QTimer>
#include <QSaveFile>
#include <QElapsedTimer>
#include <QStandardPaths>
#include <deque>
#include <functional>
#include <cstdio>
using Action = std::function<void()>;
const QColor ink("#eef3fc"), muted("#97a9bf"), soft("#657992"), line("#283342"), bg("#0d131d"),
    panel("#101924"), highlight("#5fe6ca"), gold("#ffbc66"), blue("#789aff"), coral("#ff8268");
const QColor tones[] = {highlight, gold, blue};
QString number(double v, int decimals = 1) {
    if (std::abs(v) < .5 * std::pow(10., -decimals))
        v = 0;
    return QString::number(v, 'f', decimals);
}
struct Button {
    QRect rect;
    Action action;
    QString hint;
};
struct Sample {
    double time, t, e, p, err, rad, setpoint;
    int near, mid, far;
};
class Lab : public QWidget {
    Renderer renderer;
    Engine s;
    QTimer ticker;
    std::vector<Button> buttons;
    std::deque<Sample> hist;
    struct StatePoint {
        decltype(Engine::data) data;
        double elapsed, radius, target;
        bool exact, thermo;
    };
    std::deque<StatePoint> history;
    QRect graph;
    int replay = -1;
    int indexAt(int x) const {
        int i = 219 - qRound((graph.right() - x) * 219. / (graph.width() - 1));
        return std::clamp(i - 220 + int(history.size()), 0, int(history.size()) - 1);
    }
    void restore(int index) {
        replay = index;
        playing = false;
        auto &p = history[index];
        s.elapsed = p.elapsed;
        s.radius = p.radius;
        s.target = p.target;
        s.exact = p.exact;
        s.thermo = p.thermo;
        s.data = p.data;
        refresh();
    }
    void branch() {
        if (replay < 0)
            return;
        while (int(history.size()) > replay + 1) {
            history.pop_back();
            hist.pop_back();
        }
        replay = -1;
    }
    QImage frame;
    std::vector<Ball> balls;
    QPoint cursor{-1, -1}, last, start;
    QRect view, slider[2];
    double yaw = 30, pitch = 24, zoom = 1, scale = 1;
    int focus = 18, speed = 1, drag = -1, metric = 0;
    bool interactive;
    int warmup = 0;
    void warmStep() {
        int n = std::min(warmup, s.size == 48 ? 6 : 20);
        bool requested = s.thermo;
        s.thermo = true;
        s.advance(n);
        warmup -= n;
        s.elapsed = 0;
        s.thermo = requested;
        hist.clear();
        history.clear();
        record();
        refresh();
    }
    bool analyzing = false;
    struct Trial {
        double radius, rms, delta;
        int near, middle, far;
    };
    std::vector<Trial> trials;
    bool playing = true, lod = false, dirty = true, help = false, links = true, spin = false;
    QString toast;
    QElapsedTimer elapsed;
    QPainter *pen = nullptr;
    int side = 340;
    double aa = 1.0;

  public:
    std::function<void(int)> toMatter;
    bool fragmentOpen=false;
    void matterMenu(){
        if(!toMatter)return;
        QStringList items{fragmentOpen?"Вернуться без изменений   [6]":"К сцене вещества   [6]"};
        if(fragmentOpen&&page==4)items<<"Применить фрагмент к капле";
        else if(page==1)items<<"Новая сцена из 8 атомов H";
        else if(page==2)items<<"Перенести пару H₂";
        else if(page==4)items<<"Перенести H или создать 256 копий H₂O";
        if(items.size()==1){toMatter(0);return;}
        stMenu({width()<1190?16:727,55},items,[this](int i){toMatter(i);});
    }
#include "quantum_ui.inc"
#include "studio/ui.inc"
#include "studio/test.inc"
#include "studio/movie.inc"
    explicit Lab(bool interactive = false) : interactive(interactive) {
        setWindowTitle("AXIOM   /   Квантовая лаборатория");
        resize(1400, 890);
        setMinimumSize(1060, 730);
        setMouseTracking(true);
        if (renderer.name.contains("llvmpipe"))
            playing = false;
        reset();
        if (interactive) {
            setPage(1);
            setOrbital(1);
            setQuality(true);
        }
        elapsed.start();
        connect(&ticker, &QTimer::timeout, this, [this]() {
            if (!isVisible() || isMinimized() || help || analyzing)
                return;
            if (page == 4) {
                stTick();
                return;
            }
            if (page) {
                qTick();
                if (!toast.isEmpty() && elapsed.elapsed() > 3000) {
                    toast.clear();
                    update();
                }
                return;
            }
            if (warmup) {
                warmStep();
                return;
            }
            if (playing)
                step(2 << speed);
            if (spin) {
                yaw += .24;
                refresh();
            }
            if (!toast.isEmpty() && elapsed.elapsed() > 3000) {
                toast.clear();
                update();
            }
        });
        ticker.start(33);
    }
    void record() {
        history.push_back({s.data, s.elapsed, s.radius, s.target, s.exact, s.thermo});
        if (history.size() > 220)
            history.pop_front();
        auto &d = s.data;
        hist.push_back({s.elapsed, d[5], s.total(), d[7] / s.size, d[12], s.exact ? 0 : s.radius,
                        s.thermo ? s.target : 0, int(d[8]), int(d[9]), int(d[10])});
        if (hist.size() > 20000)
            hist.pop_front();
    }
    void refresh() {
        dirty = true;
        update();
    }
    void step(int n) {
        branch();
        s.advance(n);
        record();
        refresh();
    }
    void reset() {
        hist.clear();
        history.clear();
        replay = -1;
        focus = std::min(18, s.size - 1);
        warmup = (interactive && s.size != 2 && s.backend == "Rattle") ? 600 : 0;
        s.reset(!warmup);
        record();
        home();
    }
    void home() {
        yaw = 30;
        pitch = 24;
        zoom = 1;
        refresh();
    }
    void notify(QString t) {
        toast = t;
        elapsed.restart();
        update();
    }
    void txt(QRect r, QString t, int px = 14, QColor c = ink, int weight = 500,
             int align = Qt::AlignLeft | Qt::AlignVCenter, bool mono = false) {
        QFont f(mono ? "Noto Sans Mono" : "Noto Sans");
        f.setPixelSize(px);
        f.setWeight(QFont::Weight(weight));
        pen->setFont(f);
        pen->setPen(c);
        pen->drawText(r, align, t);
    }
    void label(int x, int y, QString t, int px = 14, QColor c = ink, int w = 500) {
        txt({x, y - 16, 450, 32}, t, px, c, w);
    }
    void right(int x, int y, QString t, int px = 14, QColor c = ink, int w = 500) {
        txt({x - 280, y - 16, 280, 32}, t, px, c, w, Qt::AlignRight | Qt::AlignVCenter);
    }
    void box(QRect r, QColor color, int round = 8, QColor border = Qt::transparent) {
        pen->setPen(border == Qt::transparent ? QPen(Qt::NoPen) : QPen(border, 1));
        pen->setBrush(color);
        pen->drawRoundedRect(QRectF(r), round, round);
    }
    void rule(int x, int y, int x2, int y2, QColor c = line, double size = 1) {
        pen->setPen(QPen(c, size, Qt::SolidLine, Qt::RoundCap));
        pen->drawLine(x, y, x2, y2);
    }
    void dot(int x, int y, int r, QColor c) {
        pen->setPen(Qt::NoPen);
        pen->setBrush(c);
        pen->drawEllipse(QPoint(x, y), r, r);
    }
    void button(QRect r, QString t, Action a, bool active = false, QString hint = "", int px = 13,
                bool accent = false) {
        bool hover = r.contains(cursor);
        QColor fill = accent ? highlight : active ? QColor("#1d3d40") : QColor("#182332");
        box(r, hover ? fill.lighter(128) : fill, 7,
            accent   ? highlight
            : active ? QColor("#33746d")
                     : QColor("#2a3849"));
        txt(r, t, px,
            accent   ? bg
            : active ? highlight
            : hover  ? ink
                     : QColor("#c4d1e2"),
            600, Qt::AlignCenter);
        buttons.push_back({r, a, hint});
    }
    void range(int which, int x, int y, int width, double v, bool enable) {
        slider[which] = enable ? QRect(x, y - 12, width, 24) : QRect();
        rule(x, y, x + width, y, line, 4);
        int stop = x + qRound(width * v);
        QColor c = enable ? highlight : soft;
        rule(x, y, stop, y, c, 4);
        dot(stop, y, 7, c);
        dot(stop, y, 3, panel);
    }
    void change(int i, int x) {
        double v = std::clamp(double(x - slider[i].x()) / slider[i].width(), 0., 1.);
        if (i == 0)
            s.radius = round(35 + 45 * v) / 10;
        else
            s.target = round((80 + 420 * v) / 5) * 5;
        step(0);
    }
    QPointF project(const Ball &b) const {
        return QPointF(view.x() + view.width() * .5 + b.x * scale,
                       view.y() + view.height() * .5 - b.y * scale);
    }
    void drawScene() {
        if (dirty) {
            auto q = QQuaternion::fromEulerAngles(pitch, yaw, -10);
            balls = s.scene(q, focus, lod);
            auto span = s.size == 2 ? 8.5 : 2 * s.wall + 3.7;
            scale = std::min(view.width(), view.height()) / span * zoom;
            double factor = std::min({aa, 4096. / view.width(), 4096. / view.height()});
            int w = qRound(view.width() * factor), h = qRound(view.height() * factor);
            auto image = renderer.draw({w, h, 0, focus, float(scale * factor), 0, 0, 0}, balls);
            frame = image.size() == view.size()
                        ? image.copy()
                        : image.scaled(view.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            dirty = false;
        }
        pen->drawImage(view.topLeft(), frame);
        pen->save();
        pen->setClipRect(view);
        if (links) {
            QPen dashed(QColor(138, 207, 242, 124), 1.25, Qt::CustomDashLine, Qt::RoundCap);
            dashed.setDashPattern({2.3, 4.4});
            pen->setPen(dashed);
            for (int i = 0; i < s.size; ++i)
                for (int j = 0; j < s.size; ++j)
                    if (i != j) {
                        auto d = s.atom(3 * j) - s.atom(3 * i);
                        if (d.length() > 3.5)
                            continue;
                        for (int a = 1; a < 3; a++) {
                            auto oh = s.atom(3 * i + a) - s.atom(3 * i);
                            auto ho = d - oh;
                            if (ho.length() > 2.5 ||
                                QVector3D::dotProduct(oh.normalized(), ho.normalized()) < .8660254)
                                continue;
                            auto &b = balls[3 * i + a];
                            auto &e = balls[3 * j];
                            QLineF l(project(b), project(e));
                            double len = l.length();
                            if (len > (b.r + e.r) * scale)
                                pen->drawLine(l.pointAt(b.r * scale / len),
                                              l.pointAt(1 - e.r * scale / len));
                        }
                    }
        }
        pen->restore();
        int w = view.width(), y = view.bottom() - 35;
        label(27, 98, "Кластер воды", 23, ink, 600);
        label(28, 130, QString("%1 H₂O    /    %2 атомов").arg(s.size).arg(3 * s.size), 14, muted);
        button(
            {w - 257, 85, 104, 34}, "Атомы",
            [this] {
                lod = false;
                refresh();
            },
            !lod, "Окраска по элементам  [L]");
        button(
            {w - 147, 85, 122, 34}, "Карта LOD",
            [this] {
                lod = true;
                refresh();
            },
            lod, "Пары с выбранной молекулой  [L]");
        if (lod) {
            label(28, 162, QString("Относительно H₂O №%1").arg(focus + 1), 13, coral, 600);
        }
        double unit = scale < 22 ? 5 : scale < 53 ? 2 : scale < 104 ? 1 : scale < 205 ? .5 : .2;
        int len = qRound(unit * scale);
        rule(29, y, 29 + len, y, ink, 2);
        rule(29, y - 4, 29, y + 4, ink);
        rule(29 + len, y - 4, 29 + len, y + 4, ink);
        label(30, y - 19, number(unit, unit < 1 ? 1 : 0) + " Å", 12, muted);
        button({w - 189, y - 20, 41, 37}, "−", [this] { magnify(.86); }, false, "Отдалить", 21);
        button(
            {w - 142, y - 20, 66, 37}, number(zoom * 100, 0) + "%", [this] { home(); }, false,
            "Сброс камеры  [F]");
        button({w - 70, y - 20, 41, 37}, "+", [this] { magnify(1.16); }, false, "Приблизить", 20);
        int x = std::max(153, w / 2 - 181);
        auto key = [&](QString t, QColor c, int advance) {
            dot(x, y, 5, c);
            label(x + 13, y, t, 13, muted);
            x += advance;
        };
        if (lod) {
            key("Заряды", highlight, 101);
            key("Переход", gold, 108);
            key("Диполи", blue, 96);
        } else {
            key("Кислород", coral, 113);
            key("Водород", QColor("#e6effc"), 102);
            if (links) {
                rule(x, y, x + 4, y, muted);
                rule(x + 8, y, x + 12, y, muted);
                label(x + 21, y, "Н-связи", 13, muted);
            }
        }
    }
    void title() {
        pen->fillRect(0, 0, width(), 62, panel);
        pen->save();
        pen->translate(40, 31);
        pen->setPen(QPen(highlight, 1.65));
        pen->setBrush(Qt::NoBrush);
        for (int i = 0; i < 3; i++) {
            pen->drawEllipse(QRectF(-18, -7, 36, 14));
            pen->rotate(60);
        }
        pen->restore();
        dot(40, 31, 3, highlight);
        if (toMatter && width()<1190)
            button({62,14,104,34},"Материя ▾",[this]{matterMenu();},false,"Вернуться к веществу   [6]");
        else label(71, 30, "AXIOM", 21, ink, 700);
        rule(166, 19, 166, 43);
        tabs();
        if (toMatter && width()>=1190)
            button({727,14,116,34},"Материя  ▾",[this]{matterMenu();},fragmentOpen,"Перейти к объёмному образцу   [6]");
        int x = width() - side;
        bool live = page == 4   ? (studio->busy() || studio->turning || studio->oscillate)
                    : page == 0 ? playing
                    : page == 3 ? vPlaying
                    : twin      ? playingBoth
                                : h.moving || rotating || (electronPacket() && electronPlaying);
        QColor indicator = live ? highlight : muted;
        QString status = page == 4 ? (studio->oscillate                             ? "Колебания"
                                      : studio->motion == chem::Workshop::Analyzing ? "Расчёт мод"
                                      : studio->motion == chem::Workshop::Replay    ? "Повтор"
                                      : studio->motion == chem::Workshop::Relaxing  ? "Оптимизация"
                                      : studio->busy()                              ? "Динамика"
                                                                                    : "Пауза")
                         : page    ? qStatus()
                                   : (warmup        ? "Прогрев"
                                      : playing     ? "Симуляция идёт"
                                      : replay >= 0 ? "История"
                                                    : "Пауза");
        if (x >= (toMatter?1015:937)) {
            dot(x - 156, 31, 4, indicator);
            label(x - 143, 31, status, 13, indicator, 600);
        }
        button(
            {x + 20, 14, 126, 34}, page == 4 ? "Файл  ▾" : "Экспорт CSV",
            [this] {
                if (page == 4)
                    stFiles();
                else
                    exportCsv();
            },
            false,
            page == 4 ? "Открыть и сохранить опыт, экспортировать XYZ и CSV" : "Сохранить журнал расчёта");
        button({x + 154, 14, 111, 34}, "Снимок", [this] { capture(); }, false, "Сохранить PNG");
        button(
            {x + 273, 14, 44, 34}, "?",
            [this] {
                if (page == 4) {
                    stHelp();
                    return;
                }
                help = true;
                update();
            },
            false, "Управление и модель  [H]", 17);
        rule(0, 61, width(), 61);
    }
    void controls() {
        int l = width() - side, x = l + 22, r = width() - 23, w = r - x;
        pen->fillRect(l, 62, side, height() - 62, panel);
        rule(l, 62, l, height());
        double gap = (height() - 730) / 5.;
        int y = 91;
        label(x, y, "Система", 17, ink, 650);
        right(r, y, "H₂O", 15, highlight, 600);
        y += 32;
        label(x, y, "Число молекул", 13, muted);
        int i = 0;
        for (int n : {2, 12, 24, 48}) {
            button(
                {x + i * 75, y + 18, 69, 32}, QString::number(n),
                [this, n] {
                    if (s.size != n) {
                        s.size = n;
                        reset();
                    }
                },
                s.size == n, "Новый кластер, сброс времени");
            i++;
        }
        y += 71 + gap;
        rule(x, y, r, y);
        y += 27;
        label(x, y, "Детализация физики", 15, ink, 650);
        button(
            {r - 101, y - 14, 101, 28}, "Сравнить", [this] { analyze(); }, false,
            "Сравнение радиусов для текущего кадра  [D]", 12);
        button(
            {x, y + 23, 143, 33}, "Адаптивная",
            [this] {
                s.exact = false;
                step(0);
            },
            !s.exact, "Заряды вблизи, диполи вдали  [A]");
        button(
            {x + 151, y + 23, 143, 33}, "Все заряды",
            [this] {
                s.exact = true;
                step(0);
            },
            s.exact, "Все 9 взаимодействий на пару  [A]");
        y += 81;
        label(x, y, "Радиус полного расчёта", 13, muted);
        right(r, y, s.exact ? "∞" : number(s.radius) + " Å", 14, s.exact ? soft : highlight, 650);
        range(0, x, y + 23, w, (s.radius - 3.5) / 4.5, !s.exact);
        y += 51;
        int n = s.size * (s.size - 1) / 2;
        label(x, y, "Пары молекул", 13, muted);
        right(r, y, QString::number(n), 13);
        int prev = x, count = 0;
        for (int j = 0; j < 3; j++) {
            count += int(s.data[8 + j]);
            int end = x + w * count / n;
            if (end > prev)
                box({prev, y + 18, std::max(1, end - prev - 1), 6}, tones[j], 2);
            prev = end;
        }
        y += 45;
        for (int j = 0; j < 3; j++) {
            dot(x + 4, y, 4, tones[j]);
            label(x + 17, y, QStringList{"Заряды", "Переход", "Диполи"}[j], 13, muted);
            right(r, y, number(s.data[8 + j], 0), 13, ink, 600);
            y += 22;
        }
        y += 5 + gap;
        rule(x, y, r, y);
        y += 28;
        label(x, y, "Термостат", 16, ink, 650);
        button(
            {r - 63, y - 14, 63, 29}, s.thermo ? "Вкл" : "Выкл",
            [this] {
                s.thermo = !s.thermo;
                step(0);
            },
            s.thermo, "Слабая связь с тепловой ванной  [T]");
        y += 33;
        label(x, y, "Целевая температура", 13, muted);
        right(r, y, number(s.target, 0) + " К", 14, s.thermo ? highlight : soft, 650);
        range(1, x, y + 23, w, (s.target - 80) / 420, s.thermo);
        y += 47 + gap;
        rule(x, y, r, y);
        y += 28;
        label(x, y, QString("Молекула №%1").arg(focus + 1), 16, ink, 650);
        button(
            {r - 72, y - 15, 32, 30}, "‹",
            [this] {
                focus = (focus + s.size - 1) % s.size;
                refresh();
            },
            false, "Предыдущая", 21);
        button(
            {r - 32, y - 15, 32, 30}, "›",
            [this] {
                focus = (focus + 1) % s.size;
                refresh();
            },
            false, "Следующая", 21);
        auto u = s.atom(focus * 3 + 1) - s.atom(focus * 3), v = s.atom(focus * 3 + 2) - s.atom(focus * 3);
        double a =
            acos(std::clamp(double(QVector3D::dotProduct(u.normalized(), v.normalized())), -1., 1.)) * 180 /
            M_PI;
        y += 32;
        label(x, y, "Связи O–H", 13, muted);
        right(r, y, number(u.length(), 3) + "  /  " + number(v.length(), 3) + " Å", 13);
        y += 23;
        label(x, y, "Угол H–O–H", 13, muted);
        right(r, y, number(a) + "°", 13);
        y += 21 + gap;
        rule(x, y, r, y);
        y += 19;
        label(x, y, "Вид", 14, ink, 600);
        button(
            {x + 46, y - 15, 110, 31}, "Н-связи",
            [this] {
                links = !links;
                update();
            },
            links, "Геометрический критерий  [B]");
        button(
            {x + 164, y - 15, 130, 31}, "Вращение",
            [this] {
                spin = !spin;
                update();
            },
            spin, "Автовращение камеры  [V]");
        if (y + 41 < height() - 9)
            label(x, height() - 23, s.backend + "   /   Vulkan   /   " + renderer.name, 11, soft);
    }
    void chart() {
        int x = view.width(), y = view.bottom() + 1;
        pen->fillRect(0, y, x, height() - y, bg);
        rule(0, y, x, y);
        button(
            {24, y + 14, 46, 36}, playing ? "Ⅱ" : "▶",
            [this] {
                playing = !playing;
                update();
            },
            false, "Пуск и пауза  [Пробел]", 17, true);
        button(
            {77, y + 14, 42, 36}, "▷|",
            [this] {
                playing = false;
                step(1);
            },
            false, "Один шаг  [→]", 15);
        button({126, y + 14, 42, 36}, "↺", [this] { reset(); }, false, "Начать заново  [R]", 21);
        for (int i = 0; i < 4; i++)
            button(
                {192 + i * 54, y + 14, 48, 36}, QStringList{"½×", "1×", "2×", "4×"}[i],
                [this, i] {
                    speed = i;
                    update();
                },
                speed == i, QString("%1 шагов за кадр").arg(2 << i));
        right(x - 24, y + 32, number(s.elapsed, 2) + " фс", 18, ink, 600);
        if (x > 800)
            right(x - 200, y + 32, "Δt   0.25 фс", 13, muted);
        y += 63;
        rule(24, y, x - 24, y);
        QString names[] = {"Температура", "Полная энергия", "Ошибка сил · RMS"};
        QString units[] = {"К", "кДж/моль", "кДж/(моль·Å)"};
        auto value = [](Sample a, int i) { return i == 0 ? a.t : i == 1 ? a.e : a.err; };
        for (int i = 0; i < 3; i++) {
            int xx = 24 + i * (x - 36) / 3;
            QRect b(xx, y + 6, (x - 36) / 3 - 8, 61);
            if (i == metric || b.contains(cursor))
                box(b, QColor("#151f2d"), 6);
            dot(xx + 14, y + 23, 4, tones[i]);
            label(xx + 26, y + 23, names[i], 12, muted, 550);
            auto v =
                number(value(replay < 0 ? hist.back() : hist[hist.size() - history.size() + replay], i),
                       i == 0 ? 1 : 2);
            label(xx + 11, y + 46, v, 18, ink, 600);
            label(xx + 20 + int(v.size() * 10.4), y + 47, units[i], 12, muted);
            buttons.push_back({b,
                               [this, i] {
                                   metric = i;
                                   update();
                               },
                               QStringList{"Кинетическая температура, 9N степеней свободы",
                                           "Энергия на моль H₂O, включая стенку",
                                           "RMS векторной ошибки на атом относительно всех зарядов"}[i]});
        }
        y += 76;
        int h = height() - y - 16;
        int last = int(hist.size()) - 1, first = std::max(0, last - 219);
        double lo = value(hist.back(), metric), hi = lo;
        for (int i = first; i <= last; i++) {
            auto a = value(hist[i], metric);
            lo = std::min(lo, a);
            hi = std::max(hi, a);
        }
        double d = std::max(.05, (hi - lo) * .12);
        lo -= d;
        hi += d;
        if (metric != 1)
            lo = std::max(0., lo);
        for (int i = 0; i < 3; i++)
            rule(26, y + i * h / 2, x - 88, y + i * h / 2, line);
        right(x - 25, y + 2, number(hi, metric == 2 ? 2 : 1), 11, muted);
        right(x - 25, y + h - 2, number(lo, metric == 2 ? 2 : 1), 11, muted);
        QPainterPath path;
        QPointF at;
        for (int i = first; i <= last; i++) {
            at = QPointF(26 + (x - 115) * (219 - last + i) / 219.,
                         y + h * (hi - value(hist[i], metric)) / (hi - lo));
            if (i == first)
                path.moveTo(at);
            else
                path.lineTo(at);
        }
        auto c = tones[metric];
        pen->setBrush(Qt::NoBrush);
        pen->setPen(QPen(c, 1.6));
        pen->drawPath(path);
        path.lineTo(at.x(), y + h);
        path.lineTo(26 + (x - 115) * (219 - last + first) / 219., y + h);
        path.closeSubpath();
        QLinearGradient gradient(0, y, 0, y + h);
        c.setAlpha(66);
        gradient.setColorAt(0, c);
        c.setAlpha(0);
        gradient.setColorAt(1, c);
        pen->fillPath(path, gradient);
        dot(at.x(), at.y(), 3, tones[metric]);
        graph = {26, y, x - 114, h + 1};
        auto marker = [&](int idx, QColor color) {
            int px = graph.right() - qRound((history.size() - 1 - idx) * (graph.width() - 1) / 219.);
            rule(px, y, px, y + h, color);
            int py = y + qRound(h * (hi - value(hist[first + idx], metric)) / (hi - lo));
            dot(px, py, 4, color);
            int bx = std::clamp(px - 46, 26, x - 185);
            box({bx, y - 3, 96, 22}, panel, 4, line);
            txt({bx, y - 3, 96, 22}, number(history[idx].elapsed, 2) + " фс", 12, color, 600,
                Qt::AlignCenter);
        };
        if (replay >= 0)
            marker(replay, highlight);
        if (graph.contains(cursor) && !help)
            marker(indexAt(cursor.x()), ink);
    }
    void analyze() {
        playing = false;
        analyzing = true;
        auto packet = s.data;
        auto old = s.radius;
        auto exact = s.exact;
        trials.clear();
        for (int j = 0; j <= 10; j++) {
            s.exact = j == 10;
            s.radius = 3.5 + .5 * j;
            s.advance(0);
            auto &d = s.data;
            trials.push_back({s.exact ? 0 : s.radius, d[12], std::abs(d[7] - d[11]) / s.size, int(d[8]),
                              int(d[9]), int(d[10])});
        }
        s.radius = old;
        s.exact = exact;
        s.data = packet;
        update();
    }
    void comparison() {
        pen->fillRect(rect(), QColor(3, 8, 17, 185));
        buttons.clear();
        int x = width() / 2 - 405, y = height() / 2 - 318;
        box({x, y, 810, 636}, panel, 15, line);
        button(
            {x + 748, y + 20, 38, 34}, "×",
            [this] {
                analyzing = false;
                update();
            },
            false, "Закрыть  [Esc]", 22);
        x += 28;
        y += 37;
        label(x, y, "Точность на одном кадре", 22, ink, 650);
        label(x, y + 35,
              number(s.elapsed, 2) + " фс     /     " + QString::number(s.size) +
                  " H₂O     /     Фиксированные координаты",
              14, muted);
        label(x, y + 84, "Радиус", 13, muted, 600);
        label(x + 111, y + 84, "Пары молекул", 13, muted, 600);
        label(x + 348, y + 84, "RMS сил", 13, muted, 600);
        right(x + 737, y + 84, "|ΔU| на H₂O", 13, muted, 600);
        double peak = 0.001;
        for (auto v : trials)
            peak = std::max(peak, v.rms);
        y += 116;
        for (auto v : trials) {
            QRect b(x - 9, y - 16, 767, 33);
            bool active = (s.exact && v.radius == 0) || (!s.exact && v.radius == s.radius);
            if (b.contains(cursor) || active)
                box(b, active ? QColor("#1d3d40") : QColor("#223044"), 6);
            label(x, y, v.radius ? number(v.radius) + " Å" : "Все заряды", 14, active ? highlight : ink,
                  600);
            int total = v.near + v.middle + v.far;
            int left = x + 111, cum = 0;
            for (int j = 0; j < 3; j++) {
                cum += std::array{v.near, v.middle, v.far}[j];
                int edge = x + 111 + 198 * cum / total;
                if (edge > left)
                    box({left, y - 4, std::max(1, edge - left - 1), 8}, tones[j], 2);
                left = edge;
            }
            if (v.rms > 0)
                box({x + 348, y - 4, std::max(1, int(151 * v.rms / peak)), 8}, blue, 3);
            right(x + 572, y, number(v.rms, 3), 14, ink, 550);
            right(x + 737, y, number(v.delta, 4), 14, ink, 550);
            buttons.push_back({b,
                               [this, v] {
                                   analyzing = false;
                                   s.exact = v.radius == 0;
                                   if (v.radius)
                                       s.radius = v.radius;
                                   step(0);
                                   metric = 2;
                                   lod = true;
                               },
                               "Применить к текущему состоянию"});
            y += 35;
        }
        rule(x, y - 9, x + 752, y - 9);
        for (int j = 0; j < 3; j++) {
            int pos = x + 8 + j * 115;
            dot(pos, y + 16, 4, tones[j]);
            label(pos + 12, y + 16, QStringList{"Заряды", "Переход", "Диполи"}[j], 13, muted);
        }
        txt({x, y + 32, 755, 26},
            "Силы в кДж/(моль·Å), энергия в кДж/моль. Эталон — расчёт по всем зарядам.", 13, muted);
        txt({x, y + 63, 755, 28}, "Выберите строку, чтобы применить радиус, или нажмите Esc для выхода.",
            14, highlight, 550);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        pen = &p;
        p.setRenderHint(QPainter::Antialiasing);
        int bottom = std::clamp(height() / 4, 186, 224);
        view = {0, 62, width() - side, height() - 62 - bottom};
        buttons.clear();
        if (page == 4) {
            stPaint();
            pen = nullptr;
            return;
        }
        if (page) {
            qPaint();
            pen = nullptr;
            return;
        }
        drawScene();
        title();
        controls();
        chart();
        if (!toast.isEmpty()) {
            box({22, 176, 340, 38}, panel, 8, line);
            label(34, 195, toast, 13, highlight);
        }
        if (help) {
            p.fillRect(rect(), QColor(3, 8, 17, 185));
            int x = width() / 2 - 325, y = height() / 2 - 272;
            box({x, y, 650, 544}, panel, 16, line);
            buttons.clear();
            button(
                {x + 592, y + 21, 36, 34}, "×",
                [this] {
                    help = false;
                    update();
                },
                false, "", 22);
            x += 29;
            y += 39;
            label(x, y, "Как устроен эксперимент", 22, ink, 650);
            QStringList lines = {"Левая кнопка вращает камеру. Щелчок выбирает молекулу.",
                                 "Колесо меняет масштаб. F возвращает исходный вид.",
                                 "Пробел — пауза, → — шаг 0.25 фс, R — перезапуск.",
                                 "L — карта пар, A — метод расчёта, T — термостат.",
                                 "B — водородные связи, V — вращение. Нажмите на метрику",
                                 "под сценой для смены графика. X — сохранить траекторию в XYZ.",
                                 "← или щелчок на графике — назад. End — вперёд до конца.",
                                 "Продолжение расчёта заменит все кадры после выбранного.",
                                 "Модель гибкой воды с фиксированными зарядами и мягкой стенкой.",
                                 "D — сравнить радиусы. Вблизи 9 пар зарядов, вдали два диполя.",
                                 "Между ними переход шириной 1.5 Å. Цвет на карте показывает",
                                 "взаимодействия только с выбранной молекулой. Счётчики — все пары.",
                                 "RMS сравнивает силы с полным расчётом в тех же координатах.",
                                 "Пунктир — геометрическая оценка Н-связей. Реакций и электронов нет.",
                                 "",
                                 "Ядро: " + s.backend + "    /    Vulkan: " + renderer.name};
            y += 43;
            for (auto t : lines) {
                txt({x, y - 14, 600, 28}, t, 14, t.startsWith("Ядро") ? highlight : muted);
                y += 28;
            }
        }
        if (analyzing)
            comparison();
        if (warmup) {
            int x = (view.width() - 350) / 2, y = view.bottom() - 125;
            box({x, y, 350, 63}, panel, 10, line);
            label(x + 18, y + 23, "Прогрев  ·  " + s.backend, 14, ink, 600);
            right(x + 332, y + 23, number((600 - warmup) * .25, 0) + " / 150 фс", 13, muted);
            rule(x + 18, y + 45, x + 332, y + 45, line, 4);
            rule(x + 18, y + 45, x + 18 + 314 * (600 - warmup) / 600, y + 45, highlight, 4);
            std::erase_if(buttons, [](auto &b) { return b.rect.y() > 62 || b.rect.x() > 556; });
        }
        pen = nullptr;
    }
    void resizeEvent(QResizeEvent *) override { stDirty = dirty = qDirty = true; }
    void magnify(double k) {
        zoom = std::clamp(zoom * k, .42, 4.0);
        refresh();
    }
    void wheelEvent(QWheelEvent *e) override {
        if (page == 4) {
            stWheel(e);
            return;
        }
        if (page != 3 && !help && !twin && !analyzing && view.contains(e->position().toPoint()))
            page ? zoomQ(pow(1.12, e->angleDelta().y() / 120.))
                 : magnify(pow(1.12, e->angleDelta().y() / 120.));
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (page == 4 && e->button() != Qt::LeftButton) {
            cursor = start = last = e->position().toPoint();
            stPress(e);
            return;
        }
        if ((warmup && !page && e->position().y() > 62) || e->button() != Qt::LeftButton)
            return;
        cursor = start = last = e->position().toPoint();
        for (auto b : buttons)
            if (b.rect.contains(cursor)) {
                auto action = b.action;
                action();
                return;
            }
        if (help || analyzing)
            return;
        if (page == 4) {
            stPress(e);
            return;
        }
        if (page) {
            qPress();
            return;
        }
        if (graph.contains(cursor)) {
            drag = 3;
            restore(indexAt(cursor.x()));
            return;
        }
        for (int i = 0; i < 2; i++)
            if (slider[i].contains(cursor)) {
                drag = i;
                change(i, cursor.x());
                return;
            }
        if (view.contains(cursor))
            drag = 2;
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (page == 4) {
            if (stDrag == 4) {
                auto d = e->position().toPoint() - start;
                auto v = chem::V(d.x(), -d.y(), 0) * .00045;
                studio->impulse(studio->lens.inverse(v) / std::max(1., v.norm() / .20));
                stRefresh();
            }
            stDrag = -1;
            stRefresh();
            return;
        }
        if (page) {
            qDrag = -1;
            return;
        }
        auto pt = e->position().toPoint();
        if (drag == 2 && (pt - start).manhattanLength() < 5) {
            double front = -1e9;
            for (auto b : balls) {
                auto d = project(b) - pt;
                double z2 = b.r * b.r - QPointF::dotProduct(d, d) / (scale * scale);
                if (z2 > 0 && b.z + sqrt(z2) > front) {
                    focus = int(b.id);
                    front = b.z + sqrt(z2);
                }
            }
            refresh();
        }
        drag = -1;
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        cursor = e->position().toPoint();
        if (page == 4) {
            stMotion(e);
            return;
        }
        if (page) {
            quantumMouseMotion();
            return;
        }
        if (drag == 2) {
            yaw += (cursor.x() - last.x()) * .48;
            pitch += (cursor.y() - last.y()) * .48;
            last = cursor;
            refresh();
            return;
        }
        if (drag == 3) {
            restore(indexAt(cursor.x()));
            return;
        }
        if (drag >= 0) {
            change(drag, cursor.x());
            return;
        }
        QString hint;
        bool clickable = false;
        if (!help && !analyzing && graph.contains(cursor)) {
            hint = "Вернуться к состоянию. Продолжение заменит последующие кадры.";
            clickable = true;
        }
        for (auto &b : buttons)
            if (b.rect.contains(cursor)) {
                hint = b.hint;
                clickable = true;
            }
        if (!help && !analyzing)
            for (auto r : slider)
                if (r.contains(cursor))
                    clickable = true;
        setCursor(clickable                        ? Qt::PointingHandCursor
                  : !help && view.contains(cursor) ? Qt::OpenHandCursor
                                                   : Qt::ArrowCursor);
        setToolTip(hint);
        update();
    }
    void keyPressEvent(QKeyEvent *e) override {
        auto k = e->key();
        if (!help && !analyzing && k == Qt::Key_6 && toMatter) {
            toMatter(0);return;
        }
        if (!help && !analyzing && k == Qt::Key_5) {
            setPage(4);
            return;
        }
        if (!help && !analyzing && k == Qt::Key_4) {
            setPage(3);
            return;
        }
        if (!help && !analyzing && k >= Qt::Key_1 && k <= Qt::Key_3) {
            setPage((k - Qt::Key_0) % 3);
            return;
        }
        if (page == 4) {
            stKey(e);
            return;
        }
        if (!page && warmup)
            return;
        if (analyzing) {
            if (k == Qt::Key_Escape || k == Qt::Key_D) {
                analyzing = false;
                update();
            }
            return;
        }
        if (!page && !help && k == Qt::Key_D) {
            analyze();
            return;
        }
        if (k == Qt::Key_H || k == Qt::Key_F1) {
            help = !help;
            update();
            return;
        }
        if (k == Qt::Key_Escape) {
            if (!help && twin)
                exitTwin();
            help = false;
            update();
            return;
        }
        if (help)
            return;
        if (page) {
            qKey(k);
            return;
        }
        switch (k) {
        case Qt::Key_Left:
            restore(std::max(0, (replay >= 0 ? replay : int(history.size()) - 1) - 1));
            break;
        case Qt::Key_End:
            restore(int(history.size()) - 1);
            break;
        case Qt::Key_X:
            saveXyz();
            break;
        case Qt::Key_Space:
            playing = !playing;
            break;
        case Qt::Key_Right:
            playing = false;
            step(1);
            break;
        case Qt::Key_F:
            home();
            break;
        case Qt::Key_R:
            reset();
            break;
        case Qt::Key_A:
            s.exact = !s.exact;
            step(0);
            break;
        case Qt::Key_T:
            s.thermo = !s.thermo;
            step(0);
            break;
        case Qt::Key_B:
            links = !links;
            break;
        case Qt::Key_L:
            lod = !lod;
            refresh();
            break;
        case Qt::Key_V:
            spin = !spin;
            break;
        default:
            QWidget::keyPressEvent(e);
            return;
        }
        update();
    }
    bool csv(const QString &file) {
        QSaveFile out(file);
        if (!out.open(QIODevice::WriteOnly))
            return false;
        QTextStream t(&out);
        t.setRealNumberPrecision(14);
        t << "time_fs,temperature_K,E_kJ_mol_water,U_kJ_mol_water,force_RMS_kJ_mol_A,radius_A_zero_all,"
             "target_K_zero_off,site_pairs,mixed_pairs,dipole_pairs\n";
        for (auto v : hist)
            t << v.time << ',' << v.t << ',' << v.e << ',' << v.p << ',' << v.err << ',' << v.rad << ','
              << v.setpoint << ',' << v.near << ',' << v.mid << ',' << v.far << '\n';
        t.flush();
        return out.commit();
    }
    bool xyz(const QString &path) {
        QSaveFile out(path);
        if (!out.open(QIODevice::WriteOnly))
            return false;
        QTextStream t(&out);
        t.setRealNumberPrecision(14);
        for (const auto &pt : history) {
            t << 3 * s.size << "\nAXIOM t=" << pt.elapsed << " fs positions in angstrom\n";
            for (int i = 0; i < s.size * 3; i++) {
                auto a = &pt.data[16 + i * 6];
                t << (i % 3 ? "H " : "O ") << a[0] << ' ' << a[1] << ' ' << a[2] << '\n';
            }
        }
        t.flush();
        return out.commit();
    }
    void saveXyz() {
        ticker.stop();
        auto f = QFileDialog::getSaveFileName(this, "Экспорт траектории", "water.xyz", "XYZ (*.xyz)");
        if (!f.isEmpty())
            notify(xyz(f) ? "Траектория сохранена" : "Ошибка записи файла");
        ticker.start();
    }
    void exportCsv() {
        ticker.stop();
        auto f = QFileDialog::getSaveFileName(this, "Экспорт CSV",
                                              twin               ? "collision.csv"
                                              : page == 3        ? "vibration.csv"
                                              : electronPacket() ? "electron.csv"
                                              : page == 1        ? "hydrogen-H.csv"
                                              : page == 2 ? (h.high ? "H2-ccq.csv" : "hydrogen-H2.csv")
                                                          : "axiom.csv",
                                              "CSV (*.csv)");
        if (!f.isEmpty())
            notify((page ? quantumCSV(f) : csv(f)) ? "Журнал сохранён" : "Ошибка записи файла");
        ticker.start();
    }
    void capture() {
        ticker.stop();
        auto f = QFileDialog::getSaveFileName(this, "Снимок окна", "axiom.png", "PNG (*.png)");
        if (!f.isEmpty()) {
            QString text = grab().save(f, "PNG") ? "Снимок сохранён" : "Ошибка записи снимка";
            if (page == 4) {
                studio->tell(text);
                stRefresh();
            } else
                notify(text);
        }
        ticker.start();
    }
    int interactions() {
        help = lod = s.exact = false;
        aa = 1;
        reset();
        ticker.stop();
        playing = false;
        resize(1200, 780);
        auto click = [&](QPoint pos) {
            grab();
            QMouseEvent down(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton,
                             Qt::NoModifier);
            QMouseEvent up(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton,
                           Qt::NoModifier);
            QApplication::sendEvent(this, &down);
            QApplication::sendEvent(this, &up);
        };
        auto tap = [&](int key) {
            QKeyEvent e(QEvent::KeyPress, key, Qt::NoModifier);
            QApplication::sendEvent(this, &e);
        };
        for (int i = 0; i < 4; ++i) {
            click({width() - side + 50 + i * 75, 155});
            if (s.size != std::array{2, 12, 24, 48}[i])
                return 11;
            for (int j = 0; j < 10; j++)
                step(8);
            if (s.data[8] + s.data[9] + s.data[10] != s.size * (s.size - 1) / 2)
                return 12;
        }
        tap(Qt::Key_D);
        if (!analyzing)
            return 13;
        click({width() / 2 - 290, height() / 2 - 165 + 35 * 5});
        if (analyzing || s.radius != 6 || !lod)
            return 14;
        tap(Qt::Key_A);
        if (!s.exact || s.data[12] != 0)
            return 15;
        tap(Qt::Key_T);
        if (s.thermo)
            return 16;
        tap(Qt::Key_A);
        grab();
        click(slider[0].center());
        if (s.radius != 5.7)
            return 17;
        tap(Qt::Key_T);
        grab();
        click(slider[1].center());
        if (s.target != 290)
            return 18;
        step(12);
        tap(Qt::Key_Left);
        if (s.elapsed != 20)
            return 19;
        tap(Qt::Key_End);
        if (s.elapsed != 23)
            return 20;
        tap(Qt::Key_Right);
        if (s.elapsed != 23.25 || playing)
            return 21;
        click({view.right() - 186, 102});
        if (lod)
            return 22;
        click({view.right() - 85, 102});
        if (!lod)
            return 23;
        tap(Qt::Key_H);
        if (!help)
            return 24;
        tap(Qt::Key_Escape);
        tap(Qt::Key_B);
        if (links)
            return 25;
        for (int i = 0; i < 232; i++)
            step(1);
        click({graph.x(), graph.center().y()});
        if (history.size() != 220 || replay != 0 || s.elapsed != 26.5)
            return 26;
        tap(Qt::Key_Right);
        if (history.size() != 2 || s.elapsed != 26.75)
            return 27;
        return 0;
    }
    int performance() {
        ticker.stop();
        for (int n : {12, 24, 48}) {
            s.size = n;
            focus = std::min(18, n - 1);
            s.reset(false);
            warmup = 600;
            QElapsedTimer clock;
            clock.start();
            while (warmup)
                warmStep();
            qint64 prep = clock.elapsed();
            clock.restart();
            for (int i = 0; i < 40; i++) {
                step(4);
                auto img = grab();
                if (img.isNull())
                    return 3;
            }
            fprintf(stderr, "%s, %d H2O, 150 fs prep %lld ms, 4 steps + 1400x890 frame %.2f ms\n",
                    qPrintable(s.backend), n, (long long)prep, clock.elapsed() / 40.);
        }
        return 0;
    }
    int movie() {
        ticker.stop();
        resize(1280, 800);
        aa = 1.45;
        for (int i = 0; i < 220; i++)
            step(4);
        for (int i = 0; i < 300; i++) {
            if (i == 65) {
                lod = true;
                metric = 2;
            }
            if (i == 130)
                playing = false;
            if (i >= 140 && i < 190) {
                s.radius = 4.5 + .07 * (i - 139);
                step(0);
            }
            if (i == 205) {
                s.exact = true;
                step(0);
            }
            if (i == 234) {
                s.exact = false;
                s.radius = 4.5;
                step(0);
                playing = true;
            }
            if (i == 260)
                lod = false;
            if (playing) {
                step(4);
                yaw += .42;
            }
            refresh();
            auto image = grab().toImage().convertToFormat(QImage::Format_RGBA8888);
            if (image.size() != QSize(1280, 800))
                return 2;
            if (fwrite(image.constBits(), 1, image.sizeInBytes(), stdout) != size_t(image.sizeInBytes()))
                return 1;
        }
        return 0;
    }
    int demo(QString path, bool test) {
        ticker.stop();
        playing = false;
        aa = test ? 1 : 2;
        for (int i = 0; i < 180; i++)
            step(4);
        auto draw = [&](QString name) {
            refresh();
            auto im = grab().toImage();
            if (im.isNull() || frame.isNull() || frame.pixelColor(1, 1).alpha() != 255)
                throw std::runtime_error("No Vulkan frame");
            if (!test && !im.save(path + "/" + name + ".png"))
                throw std::runtime_error("PNG write failed");
        };
        draw("03");
        lod = true;
        metric = 2;
        draw("04");
        auto original = s.data;
        analyze();
        draw("05");
        analyzing = false;
        if (original != s.data || trials.size() != 11 || trials.back().rms != 0)
            return 5;
        if (!test && (!csv(path + "/journal.csv") || !xyz(path + "/water.xyz")))
            return 1;
        auto expected = s.data;
        restore(149);
        step(4);
        if (s.elapsed != 150.0 || history.size() != 151 || hist.size() != 151)
            return 3;
        for (int i = 0; i < 30; i++)
            step(4);
        if (s.data != expected)
            return 4;
        s.exact = true;
        step(0);
        if (s.data[12] != 0 || s.data[8] != 276)
            return 2;
        resize(1060, 730);
        draw("compact");
        help = true;
        draw("help");
        fprintf(stderr, "OK %s, %s, %d molecules, %.1f fs\n", qPrintable(renderer.name),
                qPrintable(s.backend), s.size, s.elapsed);
        return 0;
    }
};
#include "matter/host.inc"
int main(int argc, char **argv) {
    const QString mode = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
    const auto usage = R"(AXIOM 1.0   ·   Материя   /   Rattle и Vulkan
./run.sh                      Материя, полный цикл аргона
./run.sh --matter             Открыть песочницу
./run.sh --origin             От протонов и электронов к H₂
./run.sh --journey            Весь опыт от протонов до 32 молекул
./run.sh --solid              Сборка и охлаждение образца параводорода
./run.sh --grow               До 12 циклов из новой случайной смеси
./run.sh --growth-demo DIR    Циклы охлаждения, снимки, CSV, состояние AXQ
./run.sh --pressure           При одной атмосфере до 4,2 K
./run.sh --pressure-demo DIR  Выпуск давления, кадры, CSV, состояние AXQ
./run.sh --light             Из света. --game или свой вход AXL
./run.sh --photons DIR       Двенадцать фотонов. --prepare-only, --input, --verify, --glb
./run.sh --triad             Третий атом. Столкновение, --game, --wave или --table
./run.sh --recombine DIR     Три атома на одной поверхности. --reverse, --verify, --glb
./run.sh --wave3 DIR         Волновая динамика на Vulkan. Параметры --wave3 --help
./run.sh --start [FILE]       Панель запуска Vulkan и выбор молекулы
./run.sh --layers-new         Новый расчёт из 192 пар зарядов до 4,2 K в окне
./run.sh --layers-new --configure    Задать параметры сборки до запуска
./run.sh --auto [DIR]         Самосборка в окне или просмотр папки опыта
./run.sh --layers [DIR]       Слои параводорода, четыре опыта на 96 H₂
./run.sh --birth96 DIR        От 192 пар зарядов до 4,2 K, новый расчёт (Python 3)
./run.sh --pack96 DIR         Собрать 96 молекул из готовых камер
./run.sh --pack96 DIR --resume Продолжить расчёт на 96 H₂
./run.sh --study96 DIR [N]    Серия охлаждений с общей исходной укладкой, CSV
./run.sh --scan96 FILE.axp    Дифракция на Rattle, CSV. Флаг --adaptive добавляет шестую линию
./run.sh --export96 DIR X.glb  Экспорт 3D. Варианты --mode atoms, compression, pulse или state
./run.sh --vacuum [F]        Свободный образец из 96 H₂. Открыть запись AXU или свои камеры
./run.sh --vacuum-birth DIR  Получить свободный образец из зарядов, --view для просмотра
./run.sh --vacuum96 --help   Охлаждение без стенок и толчки. Сохранить AXU, CSV и XYZ
./run.sh --vacuum-paths      Квантовые пути и движение в пустом пространстве
./run.sh --isobar [F]        Давление, плотность и объём при 14–18 K или свой образец
./run.sh --echo16            Поиск отражателя в образцах при 16 K и двух средах сравнения
./run.sh --medium96 --help   Получить файл среды AXV из одной или двух записей AXN
./run.sh --isobar96 --help   Расчёт с переменным объёмом из файла 4K.axp или hot.axp
./run.sh --response [F]      Отклик двух копий, локальные импульсы и воспроизведение AXJ
./run.sh --pulse96 --help    Парное движение в фемтосекундах из теплового образца
./run.sh --thermal [F]       Пять температур, сравнение с измерениями, свой расчёт для 96 H₂
./run.sh --measure96 --help   Расчёт при заданной плотности и температуре без окна
./run.sh --gallery [X.glb]    3D-сцены, импорт GLB и 256 срезов каждого образца
./run.sh --gallery --after   Запись 5011 после двух сдвигов и охлаждения. Клавиша C для сравнения
./run.sh --gallery --pair N [--free]   Пара 5001–5012, без поля с флагом --free
./run.sh --live96 --pair N [--free]    Сдвиг из заготовки пары при 9 K
./run.sh --live96 [DIR]       Управлять слоем из Godot, сохранить и вернуть результат в расчёт
./run.sh --trace96 [DIR [N]]  История молекулы N от свободных зарядов до твёрдой фазы
./run.sh --origin96 DIR [N [OUT]]   Повторить расчёт исходной камеры, выгрузить CSV и XYZ
./run.sh --trace96-demo DIR   Снимки и проверка двух камер
./run.sh --trace96-movie      История двух молекул, RGBA 1280×800 в stdout
./run.sh --drive96 [DIR]      Приложить силу к слою при 9 К и охладить результат
./run.sh --shift96 DIR OUT LAYER ANGLE [K [SEED]]   Сдвиг из командной строки
./run.sh --drive96-demo DIR   Кадры и проверка двух сдвигов
./run.sh --drive96-movie      Две записи и их дифракция, RGBA 1280×800 в stdout
./run.sh --layers-demo DIR    Кадры и проверка слоёв в Vulkan
./run.sh --layers-movie       Видеоряд слоёв и путей, RGBA 1280×800 в stdout
./run.sh --motion [FILE]      Движение H₂, импульс и теплообмен (AXQ или AXK)
./run.sh --motion-demo DIR    Проверка движения, ветвления и проекции
./run.sh --motion-movie       Видеоряд движения H₂ в stdout, RGBA 1280×800
./run.sh --auto-from FILE     Самосборка из AXK или AXQ с 8–64 срезами
./run.sh --auto-demo DIR      Снимки встроенного опыта
./run.sh --auto-movie [DIR]   Повтор сборки, RGBA 1280×800 в stdout
./run.sh --check [--core]     Проверка поставки или только библиотеки с образцами
./run.sh --auto-test          Проверка самосборки и повтора
./run.sh --auto-live-test     Проверка с прерыванием и продолжением
./run.sh --bond FILE.axq N    Изучить молекулу с номером от 1 до 32
./run.sh --create DIR         Самосборка, выдержки, 4,2 K и эхо (Python 3)
./run.sh --peaks AXQ_ИЛИ_DIR  Проверка отражений на Rattle (Python 3)
./run.sh --create DIR --resume Продолжить расчёт по контрольным точкам
./run.sh --forge DIR          Расчёт с нуля в новую папку (Python 3)
./run.sh --forge DIR --grow N До N циклов до двух подтверждений порядка
./run.sh --forge DIR --echo   Создать вещество и измерить эхо без окна
./run.sh --game               Игра «Перенос» на Godot
./run.sh --impulse [FILE]     Удар в образце H₂ и контрольная траектория (AXK либо AXQ)
./run.sh --echo [AXV]         Волны и поиск скрытого отражателя
./run.sh --diffraction [AXQ]  Игра с выбранным образцом
./run.sh --cluster            Основное состояние четырёх молекул параводорода
./run.sh --challenges         Пять задач
./run.sh --matter-demo ПАПКА  Кадры опытов и переходов между масштабами
./run.sh --matter-test        Проверка песочницы
./run.sh --matter-movie       Видеоряд RGBA 1280×800 в stdout
./run.sh --atom               Атом водорода
./run.sh --studio             Мастерская молекул
./run.sh --open ФАЙЛ          Файлы .axq, .axr, .axm, .axiom или .xyz
./run.sh --studio-demo ПАПКА  Примеры мастерской
./run.sh --wave               Электронный пакет 1s + 2p
./run.sh --h2                 Молекула в минимуме потенциала
./run.sh --compare            Сравнение двух столкновений
./run.sh --vibrations         Колебательные уровни H₂, HD и D₂
./run.sh --water              Молекулярная динамика воды
./run.sh --quantum КАТАЛОГ    Снимки и данные опытов с водородом
./run.sh --demo КАТАЛОГ       Снимки и данные опытов с водой
./run.sh --studio-movie       1200 кадров RGBA 1280×800 в stdout
./run.sh --studio-test        Проверка мастерской
./run.sh --quantum-test       Тесты водорода и интерфейса
./run.sh --test               Тесты воды и интерфейса
./run.sh --bench              Быстродействие модуля воды
./run.sh --quantum-movie      1200 кадров RGBA 1280×800 в stdout
./run.sh --movie              300 кадров RGBA 1280×800 в stdout
)";
    if (mode == "--help" || mode == "-h") {
        fputs(usage, stdout);
        return 0;
    }
    const bool interactive = mode=="--auto-from" || mode=="--motion" || mode=="--auto-test" || mode=="--auto-live-test" || mode=="--bond" || mode=="--auto" || mode.isEmpty() || QStringList{"--matter","--origin","--journey","--journey-test","--solid","--grow","--pressure","--cluster","--challenges","--open", "--studio",  "--atom",  "--wave",
                                                           "--h2",   "--compare", "--water", "--vibrations"}
                                                   .contains(mode);
    const bool files = QStringList{"--motion-demo","--auto-demo","--matter-demo","--growth-demo","--pressure-demo","--studio-demo", "--demo", "--quantum", "--quantum-atom"}.contains(mode);
    const bool other = QStringList{"--auto-movie","--motion-movie","--matter-test","--matter-movie","--bridge-test","--studio-movie", "--studio-test", "--test",         "--quantum-test",
                                   "--bench",        "--movie",       "--quantum-movie"}
                           .contains(mode);
    if ((!interactive && !files && !other) || argc != (mode.isEmpty()                ? 1
                                                       : mode=="--bond" ? 4
                                                       : (mode=="--auto" || mode=="--auto-movie" || mode=="--motion") && argc==3 ? 3
                                                       : (files || mode=="--auto-from" || mode == "--open") ? 3
                                                                                     : 2)) {
        fputs(usage, stderr);
        return 2;
    }
    // Raw movie frames and offscreen tests must keep their declared dimensions.
    if (!interactive) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        qputenv("QT_SCALE_FACTOR", "1");
        qunsetenv("QT_SCREEN_SCALE_FACTORS");
    }
    QApplication app(argc, argv);
    try {
        QString folder;
        if (files) {
            folder = QString::fromLocal8Bit(argv[2]);
            if (folder.isEmpty() || !QDir().mkpath(folder))
                throw std::runtime_error("Cannot create output folder");
        }
        if(mode=="--auto-from"){
            matter::Experiment run({},true,QString::fromLocal8Bit(argv[2]));
            run.show();
            return app.exec();
        }
        if (mode=="--motion" || mode=="--motion-movie" || mode=="--motion-demo" || (mode=="--open" && QFileInfo(QString::fromLocal8Bit(argv[2])).suffix().toLower()=="axk")) {
            bool film=mode=="--motion-movie";
            bool demo=film||mode=="--motion-demo";
            auto example=QFileInfo(matter::Session::sample("hydrogen")).dir().filePath("connected/material/expanded.axq");
            auto source=argc==3&&!demo ? QString::fromLocal8Bit(argv[2]) : qEnvironmentVariable("AXIOM_MOTION",example);
            matter::Kinetics window(source,!demo);
            if(film) {
                QTemporaryDir out;
                if(!out.isValid()) throw std::runtime_error("Cannot create movie scratch space");
                return window.demo(out.path(),true);
            }
            if(demo)return window.demo(folder);
            window.show();
            return app.exec();
        }
        if (mode == "--auto") {
            matter::Experiment run(argc==3?QString::fromLocal8Bit(argv[2]):QString());
            run.show();
            return app.exec();
        }
        if (mode == "--auto-demo" || mode=="--auto-movie" || mode=="--auto-test" || mode=="--auto-live-test") {
            const QString source=qEnvironmentVariable("AXIOM_EXPERIMENT",
                QFileInfo(matter::Session::sample("hydrogen")).dir().filePath("connected"));
            if(mode=="--auto-movie") return matter::Experiment(argc==3?QString::fromLocal8Bit(argv[2]):source,false).movie();
            if(mode!="--auto-demo") return matter::Experiment::verify(source,mode=="--auto-live-test");
            int code=matter::Experiment(source,false).demo(folder);
            auto first=QDir(source).filePath("origin/feed/cells.csv");
            if(!code&&QFileInfo::exists(first)){
                matter::Window check(false);
                check.openBond(QDir(source).filePath("material/crystal.axq"),1,QDir(folder).filePath("bond.png"));
            }
            return code;
        }
        AxiomHost host(interactive);
        const bool openMatter=mode=="--open" && QStringList{"axm","axr","axq"}.contains(
            QFileInfo(QString::fromLocal8Bit(argv[2])).suffix().toLower());
        if(mode=="--bond"){
            auto &w=host.matterWindow();
            w.openBond(QString::fromLocal8Bit(argv[2]),QString::fromLocal8Bit(argv[3]).toInt());
            w.show();
            return app.exec();
        }
        if(mode=="--bridge-test")return host.bridge({});
        if(mode=="--growth-demo")return host.matterWindow().growthDemo(folder);
        if(mode=="--pressure-demo")return host.matterWindow().pressureDemo(folder);
        if(mode=="--matter-demo"){
            int result=host.matterWindow().demo(folder);
            return result?result:host.bridge(folder);
        }
        if(mode=="--matter-test")return host.matterWindow().selfTest();
        if(mode=="--matter-movie")return host.matterWindow().movie();
        if(mode.isEmpty()||mode=="--journey"||mode=="--journey-test"||mode=="--matter"||mode=="--solid"||mode=="--grow"||mode=="--pressure"||mode=="--cluster"||mode=="--origin"||mode=="--challenges"||openMatter){
            auto &w=host.matterWindow();
            if(mode=="--origin")w.startOrigin();
            if(mode=="--solid")w.startSolid();
            if(mode=="--grow")w.startGrowth();
            if(mode=="--pressure")w.startPressure();
            if(mode=="--journey"||mode=="--journey-test")w.startJourney(mode=="--journey-test");
            if(mode=="--cluster"){w.sample("hydrogen",true);w.startGround();}
            if(openMatter)w.open(QString::fromLocal8Bit(argv[2]));
            if(mode=="--challenges")w.showMission(0,false);
            w.show();
            return app.exec();
        }
        auto &lab=host.lab();
        if (mode == "--studio-movie")
            return lab.stMovie();
        if (mode == "--studio-test")
            return lab.stTest();
        if (mode == "--studio-demo")
            return lab.stDemo(folder);
        if (mode.isEmpty() || mode == "--studio" || mode == "--open")
            lab.setPage(4);
        if (mode == "--open")
            lab.studio->openStudy(QString::fromLocal8Bit(argv[2]));
        if (mode.startsWith("--quantum"))
            return lab.qDemo(folder, mode);
        if (mode == "--bench")
            return lab.performance();
        if (mode == "--movie")
            return lab.movie();
        if (mode == "--test") {
            int result = lab.demo("", true);
            if (!result)
                result = lab.interactions();
            if (result)
                fprintf(stderr, "Test failed: %d\n", result);
            return result;
        }
        if (mode == "--demo")
            return lab.demo(folder, false);
        if (mode == "--wave")
            lab.setOrbital(5);
        if (mode == "--h2") {
            lab.setPage(2);
            lab.h.place(lab.h.minimum);
        }
        if (mode == "--compare") {
            lab.setPage(2);
            lab.openTwin();
        }
        if (mode == "--water")
            lab.setPage(0);
        if (mode == "--vibrations")
            lab.setPage(3);
        lab.show();
        return app.exec();
    } catch (const std::exception &e) {
        fprintf(stderr, "%s\n", e.what());
        if (interactive)
            QMessageBox::critical(nullptr, "Axiom", e.what());
        return 1;
    }
}
