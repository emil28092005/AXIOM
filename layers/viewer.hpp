#pragma once
#include "history.hpp"
#include "control.hpp"
#include "birth.hpp"
#include "detector.hpp"
#include <future>
#include <optional>
#include <map>
#include "matter/view.hpp"
#include <QApplication>
#include <QMainWindow>
#include <QPainter>
#include <QTimer>
#include <QProcess>
#include <QFileDialog>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QToolTip>
#include <QDialog>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <functional>
namespace layers {
class Viewer : public QWidget {
    using Handler = std::function<void()>;
    struct Action {
        QRect r;
        Handler handler;
        QString hint;
    };
    std::vector<Action> actions;
    std::unique_ptr<Timeline> timeline;
    matter::View display;
    matter::Lens camera, lens;
    matter::Snapshot snapshot;
    QTimer clock;
    std::unique_ptr<QTemporaryDir> exportTrack;
    QString exportPath;
    bool launchScene = false;
    QProcess job, exporter;
    QImage cache;
    QPainter *g = nullptr;
    QString error, status, detail;
    QPoint hover{-1, -1}, down, previous;
    QRect scene, chart;
    fs::path current;
    bool running = false, follow = false, rotating = false, scrubbing = false, stopRequested = false;
    bool slices = false, byLayer = true, local = false, fresh = false;
    int pathIndex = 0;
    bool singlePath = true;
    std::vector<Sites> rings;
    int ringSize() const { return int(rings.size()); }
    void togglePath();
    void pathScene();
    void advancePath(int step);
    void pathGraph();
    struct Motion {
        Drives world{nullptr, &ax96_close};
        ax96_origin source{};
        struct Values {
            int hex, cube;
            double energy;
        };
        std::vector<Values> trace;
        double drift = 0;
        int layer = 2, angle = 90, strength = 3, index = 0;
        void sync(bool reset = false);
        bool inFlight() const { return ax96_remaining(world.get()) > 0; }
        int last() const { return int(trace.size()) - 1; }
    };
    std::map<fs::path, Motion> runs;
    bool driving = false;
    Motion &rig() { return runs.at(current); }
    void driveEnter();
    void driveStart();
    void driveTick();
    void driveUndo();
    void driveSave();
    void driveLoad();
    void driveCool();
    void drivePlay();
    void driveSeek(int x);
    void drivePick(QPoint p);
    void driveKey(int k);
    void driveScreen();
    void driveChart();
    void driveTools();
    void driveHeader();
    void driveScene();
    void driveDemo(int angle);
    // Replay the 8-atom chamber that produced the selected H2.
    using AtomRecord = std::shared_ptr<OriginTrace>;
    std::future<AtomRecord> reconstruct;
    fs::path tracing;
    int whichCell = -1;
    AtomRecord history;
    matter::Lens beforeTrace;
    bool atOrigin = false, nuclei = false, pendingAtoms = false, traceFailed = false;
    int seen = 0, clockAt = 0, eventBeat = 0, traceStride = 2;
    bool ready() const { return history && !history->frames.empty(); }
    int atomEnd() const { return ready() ? int(history->frames.size()) - 1 : 0; }
    void loadTrace();
    void pumpTrace(bool block = false);
    void traceTick();
    void traceLeave();
    void traceSelect(int id);
    void traceHeader();
    void traceDraw();
    void traceCapture();
    void traceAtoms();
    void traceChart();
    void traceInspector();
    void traceKey(int key);
    void traceSeek(int x);
    void tracePick(QPoint p);
    void traceSwitch(bool atoms, int index = 0);
    void tracePlay();
    void traceExport();
    void traceReturn(int next = -1);
    std::future<Detector> pending;
    std::map<std::pair<fs::path, int>, Detector> stored;
    std::optional<Detector> pattern;
    fs::path measuring;
    int measuringStage = -1;
    bool awaiting = false;
    void diffraction();
    void signalReady();
    void signalGraph();
    void signalInspector();
    void cursor(int delta);
    void pathInspector();
    void renderScene();
    void scaleBar(double length);
    int tab = -1, frame = 0, selection = 0, planeIndex = -1, beat = 0, waitNotice = 0;
    int split = 0, bottom = 0, preset = -1;

    const Observation &obs() const { return timeline->page.at(tab).at(frame); }
    int sizeHere() const { return tab < 0 ? 0 : int(timeline->page.at(tab).size()); }
    bool active() const { return job.state() != QProcess::NotRunning; }
    void tryDo(Handler);
    void tick();
    void choose(int stage, int index = -1);
    void reset();
    void open(fs::path dir, int scene = -1, int index = -1);
    void example(int i);
    void start(QStringList params, QString path = {});
    void create(bool full = false);
    void stop();
    void select(int delta);
    void play();
    void seek(int x);
    void load();
    void echo();
    void save();
    void sceneMenu();
    enum class Lab { Heat, Pressure, Response, Vacuum };
    QStringList thermalArgs(bool own, Lab instrument = Lab::Heat) const;
    void thermal(bool own, Lab instrument = Lab::Heat);
    void exportScene(bool openInGodot = false);
    void pick(QPoint);
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void closeEvent(QCloseEvent *) override;
    void text(int x, int y, const QString &, int px, QColor color, int weight = 400, int width = 0,
              int alignment = 0);
    void line(QPointF a, QPointF b, QColor c, double width = 1.);
    void dot(QPointF a, double radius, QColor c);
    void rectFill(QRect r, QColor c, QColor rim, int radius = 7);
    void button(QRect r, QString label, Handler call, QString info, bool active = false, int px = 14,
                bool bright = false, QColor ink = {});
    void notify(QString s);
    void headerBar();
    void paintScene();
    void inspector();
    void graph();
    void paused();
    void body();
    void changed() {
        cache = {};
        update();
    }

  public:
    explicit Viewer(fs::path dir = {}, bool live = true);
    int check(const fs::path &out);
    int movie();
    int liveTest();
    void launchDrive();
    void generate(bool configure, bool classical = false, QString path = {});
    void launchTrace(int id = 0);
    int traceTest(const fs::path &out);
    int traceFilm();
    int driveTest(const fs::path &out);
    int driveFilm();
};
} // namespace layers
