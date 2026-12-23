#pragma once
#include "dynamics.h"
#include "modes.h"
#include "../render.h"
#include <QColor>
#include <QElapsedTimer>
#include <QPoint>
#include <QStringList>
#include <deque>
#include <optional>

namespace chem {
struct Preset {
    QString name;
    Atoms atoms;
    int focus;
};
const std::vector<Preset> &presets();
QString formula(const Atoms &);
QString symbol(int type);
struct Geometry {
    Atoms atoms;
    int selected = -1;
    QString name;
    int model = 2;
};
struct Lens {
    double yaw = -.45, pitch = .42, px = 100, zoom = 1, span = 4;
    V target;
    QPointF pan;
    QRect viewport;
    void fit(const Atoms &, bool home = true);
    void resize(QRect);
    V rotate(V) const;
    V inverse(V) const;
    V camera(V r) const;
    QPointF project(V r) const;
    V at(QPointF, double depth) const;
};
struct Frame {
    Atoms atoms;
    double time = 0, u = 0, k = 0, force = 0, dipole = 0, dt = 0, gamma = 0;
    double total() const { return u + k; }
};
struct Workshop : Geometry {
    int tab = 0, moOffset = 0, comparedLevel = -1;
    bool moView = false, section = false, showNuclei = true;
    double densityIso = .018, amplitudeIso = .068, cut = 0;
    Atoms compared;
    std::optional<Result> comparison;
    const Result *otherSurface();
    int orbital() const;
    std::vector<float> field() const;
    double &iso() { return moView ? amplitudeIso : densityIso; }
    Harmonics harmonic;
    std::vector<Mode> lightModes;
    int chosen = 0;
    double phase = 0, amplitude = .125;
    bool oscillate = false, afterRelax = false, arrows = true;
    bool spectrumReady() const { return harmonic.ready() && harmonic.matches(atoms, model); }
    void vibrate();
    void recalculateMasses();
    void changeIsotope(bool all);
    void excite();
    void escapeSaddle(double sign);
    void choose(int index);
    V position(int index) const;
    V displacement(int index) const;
    void animate();
    Integrator integrator;
    Minimizer optimizer;
    enum Motion { Stopped, Running, Relaxing, Analyzing, Replay };
    Motion motion = Stopped;
    int current = 0;
    bool graph = false, search = false;
    double stepSize = .10, friction = 0;
    std::deque<Frame> log, alternative;
    static constexpr int historyLimit = 6001;
    int pendingChoice = -1;
    std::optional<double> saddleEnergy;
    void replay();
    void swapBranch();
    void demoBranch();
    void saveStudy(const QString &file) const;
    void openStudy(const QString &file);
    void importXYZ(const QString &file);
    void exportXYZ(const QString &file, bool whole) const;
    void exportCSV(const QString &file, bool modes = false) const;
    void resetLog(bool minimization = false);
    void record(double time);
    void seek(int i);
    void relax();
    void play();
    void advance();
    void warm(double temp);
    void impulse(V velocity);
    void stop() {
        motion = Stopped;
        afterRelax = false;
        oscillate = false;
    }
    bool busy() const { return motion != Stopped; }
    void truncate();
    void switchModel(int);
    double temperature() const { return temperatureOf(atoms); }

    Result surface;
    Lens lens;
    std::deque<Geometry> back, next;
    enum Tool { Move, Add, Measure };
    Tool tool = Move;
    int element = 0;
    std::vector<int> measure;
    bool labels = false, forces = false, turning = false;
    QString message;
    QElapsedTimer shown;
    Workshop();
    bool apply(Geometry, bool remember = true);
    void load(int preset);
    void undo(bool forward);
    void saveUndo();
    void select(int);
    void erase();
    void insert(V);
    bool relocate(V, bool remember = true);
    void substitute(int);
    void pin();
    int pick(QPointF) const;
    int count() const { return int(atoms.size()); }
    int electrons() const;
    bool active() const { return selected >= 0 && selected < count(); }
    std::vector<int> neighbours(int) const;
    QString tag(int i) const { return symbol(atoms.at(i).type) + " " + QString::number(i + 1); }
    void tell(QString msg) {
        message = msg;
        shown.restart();
    }
    bool toast() const { return !message.isEmpty() && shown.elapsed() < 3400; }
    std::vector<Ball> scene() const;
    static bool displayBond(const Atoms &, const Result &, int, int);
};
} // namespace chem
