#pragma once
#include "view.hpp"
#include "axiom_motion.h"
#include <QPainter>
#include <QTimer>
#include <QWidget>
#include <deque>
#include <functional>

namespace matter {
class Kinetics final : public QWidget {
    using Motion = std::unique_ptr<ax_motion, decltype(&ax_motion_destroy)>;
    using Path = std::unique_ptr<ax_cryo, decltype(&ax_cryo_destroy)>;
    using Handler = std::function<void()>;
    struct Control {
        QRect r;
        Handler call;
        QString info;
    };
    struct Step {
        ax_motion_frame state;
        QByteArray bytes;
        double bath, goal;
    };
    Motion system{nullptr, ax_motion_destroy};
    Step start;
    std::deque<Step> history;
    int index = 0, pick = 0, stride = 1;
    double bath = 0, goal = 0;
    bool running = false, grabView = false, aim = false, trails = true, scrub = false, thermalChart = true;
    uint64_t seed = 975;
    QString fileName, message;
    QPoint pointer{-1, -1}, press, previous;
    QTimer clock;
    View display;
    Lens cam, lens;
    Snapshot data;
    QImage picture;
    QPainter *p = nullptr;
    QRect scene, timeline, sizeBar;
    std::vector<Control> controls;
    const ax_motion_frame &sample() const { return history.at(index).state; }
    Step save() const;
    void readFile(const QString &path);
    void restore(const Step &frame);
    void reset();
    void seek(int target);
    void append();
    void advance();
    void throttle(double target);
    void volume(double target);
    void kick(QPointF d);
    void select(int id);
    void exportState(const QString &path, bool quantum);
    bool projectable() const;
    void render(QRect area);
    void transport(QRect area);
    void panel(QRect area);
    void header();
    void key(int code);
    void handle(Handler action);
    void choose();
    void saveAs(bool quantum);
    enum class Destination { Assembly, Game };
    void transfer(Destination target);
    void text(QRect r, const QString &label, int size, QColor col, int weight = 480,
              Qt::Alignment flags = Qt::AlignVCenter | Qt::AlignLeft);
    void button(QRect r, const QString &title, Handler action, QString info = {}, int style = 0);
    void line(QPointF a, QPointF b, QColor col, qreal width = 1);
    void dot(QPointF a, double radius, QColor col);
    void slide();
    void plotPosition();
    bool slideActive = false;

  public:
    explicit Kinetics(const QString &input, bool live = true);
    int demo(const QString &directory, bool film = false);

  protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void leaveEvent(QEvent *) override;
};
} // namespace matter
