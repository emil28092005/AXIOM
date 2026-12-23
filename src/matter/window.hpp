#pragma once
#include "session.hpp"
#include "growth.hpp"
#include "provenance.hpp"
#include "axiom_cluster.h"
#include "axiom_cryo.h"
#include <QWidget>
#include <QTimer>
#include <QElapsedTimer>
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QMenu>
#include <QDialog>
#include <functional>
#include <atomic>
#include <array>

namespace matter {
using Action = std::function<void()>;
struct Region {
    QRect rect;
    Action click;
    QString tip, tag;
};
class Window : public QWidget {
  public:
    explicit Window(bool live = true);
    std::function<void(int)> laboratory;
    std::function<void(const Snapshot &, int)> inspect;
    void startOrigin();
    void startJourney(bool checkRun = false);
    void startGround();
    void startSolid(bool fromWorld = false, uint64_t seed = 7);
    void startGrowth();
    void grow();
    int growthDemo(const QString &path);
    void startPressure();
    int pressureDemo(const QString &path);
    void sample(QString slug, bool initial = false);
    void open(QString path);
    void openBond(const QString &path,int index,const QString &shot={});
    void fromWater(double mass, QString source);
    void fromHydrogen(double mass);
    void hydrogenSites(double mass, const std::vector<ax_body> &points);
    void applyCluster(const std::vector<ax_body> &patch);
    const Snapshot &sampleState() const { return now; }
    void selectSite(int id) { mark(id); }
    void showMission(int id, bool start);
    void stop();
    int demo(const QString &folder);
    int selfTest();
    int movie();
    void shutdown();

  protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void leaveEvent(QEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void closeEvent(QCloseEvent *) override;
    bool event(QEvent *) override;

  private:
    struct Origin {
        struct Trace {
            ax_transition photon;
            ax_radiation light;
            double time;
        };
        ax_plasma gas{};
        ax_radiation light{10000, 1.e11, 18, 0};
        ax_rates rates{};
        bool visible = false, playing = false, sequence = false;
        int seed = 31, frameElapsed = -1;
        std::vector<Trace> log;
        QElapsedTimer pace;
        QImage cells;
        uint32_t mask = 0;
    } origin;
    int journey = 0;
    bool testingJourney = false;
    void pause();
    void resetOrigin();
    void closeOrigin();
    void flashOrigin();
    void stepOrigin();
    void drawOrigin();
    void confine();
    void saveOrigin(const QString &path) const;
    void exportOrigin();
    struct Ground {
        bool visible = false, running = false, points = false, rotating = false;
        int goal = 40, current = 0;
        float yaw = 23, pitch = 17;
        ax_projector config{4, 384, 971, .0004};
        std::shared_ptr<ax_cluster> run;
        std::future<ax_estimate> pending;
        ax_estimate e{};
        std::vector<ax_estimate> trace;
        std::vector<ax_pose> ensemble, history;
        std::array<double, AX_DISTANCE_BINS> distances{};
        QImage frame;
        bool dirty = true;
    } ground;
    void restartGround();
    void closeGround();
    void stepGround();
    void finishGround();
    void tickGround();
    void drawGround();
    void switchGround();
    void poseGround(int delta);
    void exportGround();
    void saveGround(QString path) const;
    std::future<Sources> preparation;
    std::shared_ptr<std::atomic_bool> cancelPreparation;
    void prepareCells();
    struct Microscope;
    std::shared_ptr<Microscope> scope;
    void enterBond(int molecule = 0);
    void leaveBond();
    void changeBondDistance(double r);
    void dragBond(int x);
    void sampleBond();
    void drawBond();
    void bondPanel(QRect a);
    void bondPlot(QRect a);
    void saveBond(const QString &path) const;
    void exportBond();
    struct Solid {
        struct Frame {
            ax_sample state{};
            int at = 0;
            double target = -1;
            ax_volume_stats volume{};
            double molar() const {
                return .602214076 / double(AX_MOLECULES) *
                       (target >= 0 ? volume.mean_volume_A3 : state.box * state.box * state.box);
            }
            double density() const { return double(AX_MOLECULES) / (state.box * state.box * state.box); }
            std::vector<ax_vec> points; // up to 32 beads per molecule for drawing
            std::array<double, 9 * 13> diffraction{};
        };
        bool visible = false, running = false, scheduled = false, dirty = true, rotating = false;
        bool fromWorld = false, labels = false;
        bool inside = false, movingR = false, sliced = false, difference = false;
        double bondLength = .76, bondYaw = 0, bondPitch = 0;
        QRect distancePlot;
        Growth growth;
        int goal = 2300, total = 0, current = 0, mode = 0, select = -1;
        float yaw = 24, pitch = 17, zoom = 1;
        double temperature = 60, pressure = -1;
        int ramp = -1;
        bool volumePlot = false;
        uint64_t seed = 7;
        QByteArray loaded;
        Sources sources{};
        std::shared_ptr<ax_cryo> run;
        std::vector<Frame> trace;
        std::future<Frame> pending;
        QImage frame;
        Lens cam;
        Snapshot data;
        QRect field, plot;
    } solid;
    void closeSolid();
    void newSolidPoint(const QByteArray &data);
    void exportQuantum(bool play = false);
    struct Medium {
        double pressure = 0, molar = 0, bulk = 0, speed = 0;
        int available = 0;
        unsigned limited = 0;
    };
    Medium medium() const;
    void exportMedium();
    void saveMedium(const QString &path) const;
    void pressureMenu(QPoint position);
    void applyPressure(double target, bool ramp = false);
    void drawVolume(QRect plot);
    void saveQuantum(const QString &path) const;
    void restartSolid(uint64_t seed);
    void switchSolid();
    void stepSolid();
    void finishSolid();
    void tickSolid();
    void coolSolid(double temperature, bool refine = false);
    void drawSolid();
    void solidView(QRect area);
    void solidPanel(QRect area);
    void solidPlot(QRect area);
    void browseSolid(int index);
    void exportSolid(bool xyz = false);
    void saveSolid(QString path, bool xyz = false) const;
    static Solid::Frame readSolid(ax_cryo *q, int sweep);
    Session sim;
    View display;
    Lens lens;
    Mission game;
    const Snapshot &now = sim.now;
    const ax_stats &s = now.s;
    const ax_config &c = now.c;
    const ax_properties &m = now.m;
    bool live, playing = false, replaying = false, spinning = false, dirty = true;
    bool help = false, autoFocus = false;
    bool showAxes = true, showTags = false, showVelocity = false;
    int side = 360, top = 62, bottom = 145, sub = 0, chart = 0, speed = 2;
    int tool = -1, lessonMask = 0;
    double radius = 2.3, depth = 0, strength = .55, bathTau = 0;
    QTimer ticker;
    QElapsedTimer clock, noticeTimer;
    enum Drag { None, Orbit, Pan, Temperature, Timeline, Brush, Size, Cut };
    Drag drag = None;
    QPoint mouse{-100, -100}, press, last;
    float pickZ = 0;
    bool moved = false;
    QRect view, temperatureSlider, timeline, sizeSlider, cutSlider;
    QString notice, caption, chapter;
    int toastType = 0;
    QPainter *p = nullptr;
    QImage cache;
    QVector<Region> controls;
    std::vector<std::pair<float, float>> pairCurve;
    QByteArray curveAt;
    QString fatal;
    void tick();
    void afterStep();
    void beginLive();
    void replay();
    void one();
    void seek(int index);
    void reset();
    void refresh();
    void resetView(bool fit = true);
    void changeMode(int id);
    void setTool(int id);
    void setTarget(double t);
    void setIsolated(bool isolated);
    void setTab(int id);
    void resizeBox(double factor);
    void gameStart(int id);
    void clearGame();
    void jump(int page = 4);
    void focus();
    int selected() const;
    void mark(int id);
    void fitAndFocus(bool on);
    void alert(QString text, bool danger = false);
    void guarded(Action fn);
    void dragTo(QPoint pos);
    void useBrush(QPoint pos, QPoint d);
    QVector3D brushPoint(QPoint pos) const;
    void layout();
    void readView();
    QJsonObject viewJson() const;
    QString species(bool abbrev = false) const;
    QString model() const;
    QString units(int n) const;
    QString phase() const;
    QString simtime(double t) const;
    QString timeStep() const;
    QString toolLabel(int id) const;
    int speedTicks() const;
    bool light() const { return c.material == AX_HYDROGEN; }
    void drawApp();
    void drawHeader();
    void drawScene();
    void drawBox();
    void drawAxes();
    void drawToolbox();
    void drawPanel();
    void drawState(QRect r);
    void drawWorld(QRect r);
    void drawTasks(QRect r);
    void drawPlot();
    void drawSelection(QRect r);
    void drawRdf(QRect r);
    void drawHelp();
    void drawToast();
    void updateRdf();
    void rule(int x, int y, int u, int v, QColor color, float width = 1);
    void dot(int x, int y, float r, QColor color);
    void box(QRect r, QColor color, int radius = 8, QColor outline = Qt::transparent);
    void text(QRect r, QString label, int size, QColor color, int weight = 400,
              int align = Qt::AlignLeft | Qt::AlignVCenter, bool mono = false);
    void label(int x, int cy, QString str, int size, QColor color, int weight = 400, int width = 0);
    void right(int x, int cy, QString str, int size, QColor color, int weight = 500, int width = 230);
    void body(QRect r, QString str, int size, QColor color, int weight = 450);
    void icon(int x, int y, QString name, QColor color, int size = 18);
    void hit(QRect r, Action action, QString tip = {}, QString tag = {});
    void button(QRect r, QString title, Action action, bool on = false, QString tip = {}, QString tag = {},
                QString glyph = {}, bool primary = false, int px = 13);
    void slider(QRect &bar, QRect rect, double value, QColor accent, Drag d, QString hint);
    void row(QRect area, int y, QString name, QString value, QColor color);
    void pop(QPoint pos, QStringList names, std::function<void(int)> act, int current = -1);
    void toolsMenu(QPoint pos);
    void colorsMenu(QPoint pos);
    void speedMenu(QPoint pos);
    void graphMenu(QPoint pos);
    void presets(QPoint pos);
    void fileMenu(QPoint pos);
    void files(int choice);
    void newScene(int material = -1);
    void userNumber(QString title, QString label, double value, double low, double high, int places,
                    std::function<void(double)> done);
    void saveScreenshot(QString path);
    int indexFor(int x) const;
    void toggleHelp();
    void configureBrush();
    void compare();
    void toggleSlice();
};
} // namespace matter
