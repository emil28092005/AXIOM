#pragma once
#include "provenance.hpp"
#include <QWidget>
#include <QTimer>
#include <QProcess>
#include <QJsonObject>
#include <QPainter>
#include <array>
#include <functional>

namespace matter {
QString simulationLauncher();
// Passive Vulkan observer of the calculation done in create.py. No
// positions are inferred from measurements or interpolated here.
class Experiment final : public QWidget {
    using Handler = std::function<void()>;
    using Object = QJsonObject;
    struct Stage {
        std::vector<Object> rows;
        qint64 size = -1;
    };
    struct Link {
        QRect hit;
        Handler call;
        QString help;
    };
    std::array<Stage, 8> stages;
    std::vector<int> chapters{0, 1, 2, 3, 4, 5, 6};
    std::vector<Link> links;
    View display;
    Lens cam, picking;
    Snapshot visible;
    Sources cells{};
    ax_sample inventory{};
    bool hasSample = false, hasSource = false, showPeaks = false, fromMotion = false;
    int chosen = -1;
    QPoint press;
    void parents();
    void inspect(int id);
    QString solidPath() const;
    void openSelected();
    QProcess job;
    QTimer clock;
    QString root, seed, message, log;
    bool follow = true, play = false, rotate = false, scrub = false, stopping = false;
    int tab = -1, frame = 0, latest = -1, branch = 1, beat = 0, rounds = 6;
    QPoint pointer{-1, -1}, last;
    QRect scene, chart;
    QImage picture;
    QPainter *p = nullptr;
    QString file(const QString &item) const;
    bool active() const;
    void read();
    void launch(const QStringList &options = {});
    void pause();
    void external(const QStringList &args);
    void select(int chapter, int point = -1);
    void seek(int x);
    void render(QRect area, const Object &row);
    void graph(QRect r, const Object &row);
    void spectrum(QRect r);
    void peaks(QRect r, const QJsonArray &families);
    void panel(QRect r, const Object &row);
    void bar();
    void text(QRect r, const QString &label, int size, QColor color, int weight = 480,
              Qt::Alignment align = Qt::AlignVCenter | Qt::AlignLeft);
    void rule(int x, int y, int u, int v, QColor c, qreal w = 1);
    void dot(int x, int y, double r, QColor c);
    void button(QRect rect, const QString &label, Handler call, QString hint = {}, int style = 0);
    Object current() const;
    int count() const;
    void tick();

  public:
    explicit Experiment(QString directory = {}, bool live = true, QString from = {});
    ~Experiment() override;
    int demo(const QString &dest);
    int movie();
    static int verify(const QString &source, bool full);

  protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void leaveEvent(QEvent *) override;
    void closeEvent(QCloseEvent *) override;
};
} // namespace matter
