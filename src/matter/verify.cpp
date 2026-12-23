#include "window.hpp"
#include <QApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QLineF>
#include <cstdio>
namespace matter {
namespace {
void require(bool ok, QString label) {
    if (!ok)
        throw std::runtime_error(label.toStdString());
}
} // namespace
int Window::demo(const QString &path) {
    resize(1400, 890);
    auto capture = [&](QString name) {
        notice.clear();
        mouse = {-100, -100};
        refresh();
        saveScreenshot(path + "/" + name + ".png");
        require(fatal.isEmpty(), fatal);
    };
    sample("argon", true);
    sim.previous.reset();
    capture("01-argon");
    sample("hydrogen", true);
    capture("02-hydrogen");
    sample("water", true);
    capture("03-water");
    sample("silicon", true);
    capture("04-silicon");
    sample("ice", true);
    gameStart(2);
    capture("05-challenge");
    sample("water", true);
    lens.mode = Atoms;
    lens.color = Speed;
    lens.cut = .03;
    sub = 1;
    capture("06-section");
    sample("merge", true);
    sim.seek(48);
    capture("11-merge");
    sample("argon", true);
    sub = 2;
    capture("12-tasks");
    gameStart(0);
    sim.bath(300, 7);
    sim.step(15500);
    sim.bath(300, 0);
    afterStep();
    for (int k = 0; k < 26; ++k) {
        sim.step(50);
        afterStep();
    }
    capture("13-complete");
    startOrigin();
    for (int i = 0; i < 5; i++)
        stepOrigin();
    capture("14-origin");
    resize(1060, 730);
    for (int i = 0; i < 3; i++)
        stepOrigin();
    capture("15-captured");
    saveOrigin(path + "/photons.csv");
    resize(1400, 890);
    origin.light.flux_cm2_s = 5.e18;
    stepOrigin();
    capture("16-ionized");
    closeOrigin();
    sample("hydrogen", true);
    startGround();
    for (int i = 0; i < 46; i++) {
        stepGround();
        finishGround();
    }
    require(!ground.running && ground.e.snapshots > 0, "projection blocks");
    capture("17-cluster");
    ground.points = ground.dirty = true;
    capture("18-distribution");
    resize(1060, 730);
    capture("19-small");
    closeGround();
    resize(1400, 890);
    sample("transfer", true);
    sim.seek(190);
    capture("20-game");
    startSolid();
    auto until = [&](int limit) {
        while (solid.total < limit) {
            stepSolid();
            finishSolid();
        }
    };
    solid.yaw = 10;
    solid.pitch = 8;
    until(800);
    capture("21-disordered");
    until(2300);
    capture("22-solid");
    enterBond(1);
    capture("28-bond");
    saveBond(path + "/bond.csv");
    solid.difference = true;
    solid.sliced = true;
    changeBondDistance(.85);
    capture("29-bond-difference");
    leaveBond();
    solid.select = -1;
    solid.mode = 1;
    solid.dirty = true;
    capture("23-paths");
    solid.mode = 2;
    capture("24-diffraction");
    solid.mode = 3;
    solid.dirty = true;
    solid.yaw = 5;
    solid.pitch = 3;
    capture("27-periodic");
    solid.yaw = 24;
    solid.pitch = 17;
    saveSolid(path + "/solid.csv");
    saveSolid(path + "/solid.xyz", true);
    resize(1060, 730);
    solid.mode = 0;
    solid.dirty = true;
    capture("25-small-solid");
    enterBond(11);
    capture("30-small-bond");
    leaveBond();
    solid.select = -1;
    resize(1400, 890);
    coolSolid(60);
    until(3200);
    capture("26-reheated");
    closeSolid();
    return 0;
}
int Window::selfTest() {
    QTemporaryDir tmp;
    require(tmp.isValid(), "temporary directory");
    auto paint = [&] {
        auto img = grab().toImage();
        require(!img.isNull() && fatal.isEmpty(), "render " + fatal);
        for (auto &b : controls)
            require(rect().contains(b.rect.adjusted(1, 1, -1, -1)), "button outside window " + b.tag);
        return img;
    };
    auto target = [&](QString tag) {
        for (auto &b : controls)
            if (!tag.isEmpty() && b.tag == tag && b.click)
                return b.rect.center();
        throw std::runtime_error(("missing control " + tag).toStdString());
    };
    auto mouseAt = [&](QEvent::Type type, QPoint pt, Qt::MouseButton trigger, Qt::MouseButtons down) {
        QMouseEvent ev(type, pt, pt, trigger, down, Qt::NoModifier);
        QApplication::sendEvent(this, &ev);
    };
    auto click = [&](QPoint p) {
        mouseAt(QEvent::MouseButtonPress, p, Qt::LeftButton, Qt::LeftButton);
        mouseAt(QEvent::MouseButtonRelease, p, Qt::LeftButton, Qt::NoButton);
    };
    auto press = [&](QString id) { click(target(id)); };
    auto key = [&](int k) {
        QKeyEvent e(QEvent::KeyPress, k, Qt::NoModifier);
        QApplication::sendEvent(this, &e);
    };
    resize(1060, 730);
    paint();
    require(s.count == 216 && s.ordered >= 115 && !playing, "argon initial");
    auto init = sim.at().bytes;
    press("step");
    require(s.steps == 140001 && sim.previous.has_value(), "step and fork");
    key(Qt::Key_B);
    require(sim.at().bytes == init, "return to previous trajectory");
    paint();
    press("timeline");
    require(sim.film.index > 145 && sim.film.index < 175, "scrub");
    press("degree265");
    require(c.temperature == 265, "thermal preset");
    press("bath");
    require(c.tau == 0, "NVE");
    press("play");
    require(playing, "play");
    sim.request(12);
    stop();
    require(!playing && !sim.busy(), "transaction finished");
    key(Qt::Key_P);
    require(replaying && sim.film.index == 0, "replay");
    key(Qt::Key_Space);
    require(!replaying, "stop replay");
    key(Qt::Key_3);
    paint();
    require(lens.mode == Surface, "surface");
    key(Qt::Key_2);
    require(lens.mode == Contacts, "contacts");
    key(Qt::Key_1);
    key(Qt::Key_X);
    require(lens.cut == 0, "section");
    key(Qt::Key_X);
    press("tab1");
    paint();
    press("velocity");
    require(showVelocity, "arrows");
    double prior = c.box;
    press("box1");
    require(c.box > prior, "resize");
    press("tab2");
    paint();
    press("mission0");
    paint();
    require(game.active() && s.count == 8 && !s.domains, "H challenge");
    sim.step(15500);
    afterStep();
    press("bath");
    require(!c.tau, "isolate H");
    for (int j = 0; j < 26; ++j) {
        sim.step(50);
        afterStep();
    }
    require(game.won, "first mission complete");
    paint();
    press("next-task");
    require(game.index == 1, "next level");
    key(Qt::Key_F1);
    paint();
    key(Qt::Key_Escape);
    require(!help, "help");
    sample("water", true);
    resize(1400, 890);
    paint();
    press("view0");
    paint();
    auto b = std::max_element(now.bodies.begin(), now.bodies.end(), [&](const auto &a, const auto &b) {
        return lens.project(vec(a.position)).z() < lens.project(vec(b.position)).z();
    });
    QPoint pt = lens.project(vec(b->position)).toPoint() + view.topLeft();
    click(pt);
    require(selected() >= 0, "particle pick");
    paint();
    press("unselect");
    double K = s.kinetic;
    press("tool0");
    click(pt);
    require(s.kinetic > K, "heat");
    K = s.kinetic;
    press("tool1");
    click(pt);
    require(s.kinetic < K, "cool");
    press("tool2");
    mouseAt(QEvent::MouseButtonPress, pt, Qt::LeftButton, Qt::LeftButton);
    mouseAt(QEvent::MouseMove, pt + QPoint(17, 0), Qt::NoButton, Qt::LeftButton);
    mouseAt(QEvent::MouseButtonRelease, pt + QPoint(17, 0), Qt::LeftButton, Qt::NoButton);
    require(s.work != 0, "brush work");
    int n = s.count;
    setTool(AX_ERASE);
    click(pt);
    require(int(s.count) < n, "erase");
    n = s.count;
    setTool(AX_ADD);
    click(pt);
    require(int(s.count) > n, "add");
    key(Qt::Key_Escape);
    require(tool == -1, "cursor");
    auto archive = tmp.filePath("пример.axr");
    lens.pitch = 31;
    lens.radii = .64;
    sim.saveFile(archive, true, viewJson());
    auto expected = sim.at().bytes;
    sample("silicon", true);
    paint();
    open(archive);
    require(sim.at().bytes == expected && lens.pitch == 31 && std::abs(lens.radii - .64) < 1.e-5,
            "window save/load");
    sample("hydrogen", true);
    auto a = paint();
    press("view2");
    auto bimg = paint();
    require(a != bimg, "view change");
    key(Qt::Key_F1);
    paint();
    key(Qt::Key_F1);
    paint();
    press("ground");
    paint();
    require(ground.visible && ground.running, "projector");
    stepGround();
    key(Qt::Key_Space);
    require(!ground.running && ground.trace.size() == 1, "stop worker");
    saveGround(tmp.filePath("ground.csv"));
    paint();
    press("solid");
    paint();
    require(solid.visible && solid.trace.size() == 1 && solid.trace[0].state.traced,
            "Bulk sample from 8 cells");
    stepSolid();
    press("cryo-pause");
    paint();
    require(!solid.running && solid.total == 10, "Stop bulk worker");
    auto centres = paint();
    saveQuantum(tmp.filePath("before-bond.axq"));
    press("cryo-bond");
    auto density = paint();
    require(solid.inside && solid.select == 1 && solid.bondLength > .75 && solid.bondLength < .79,
            "Resolve H2");
    press("bond-slice");
    press("bond-mode1");
    require(paint() != density, "FCI density difference");
    press("bond-plot");
    require(std::abs(solid.bondLength - .8) < .004, "Drag bond length");
    press("sample-bond");
    require(solid.bondLength > .4 && solid.bondLength < 1.2, "Draw from radial probability");
    press("minimum-bond");
    require(std::abs(solid.bondLength - .7414) < .003, "FCI potential minimum");
    key(Qt::Key_PageUp);
    paint();
    require(solid.select == 32, "Parent of last molecule");
    saveBond(tmp.filePath("h2.csv"));
    require(QFile(tmp.filePath("h2.csv")).size() > 39000, "Export bond distribution");
    press("bond-back");
    paint();
    require(!solid.inside && solid.select == 32, "Return to crystal");
    saveQuantum(tmp.filePath("after-bond.axq"));
    QFile f1(tmp.filePath("before-bond.axq")), f2(tmp.filePath("after-bond.axq"));
    require(f1.open(QIODevice::ReadOnly) && f2.open(QIODevice::ReadOnly) && f1.readAll() == f2.readAll(),
            "Observation preserves complete sample");
    press("cryo-mode1");
    require(paint() != centres, "Path display");
    key(Qt::Key_3);
    paint();
    require(solid.mode == 3, "Periodic copies");
    key(Qt::Key_4);
    paint();
    require(solid.mode == 2, "Diffraction");
    key(Qt::Key_Left);
    paint();
    require(solid.current == 0, "Inspect initial sample");
    key(Qt::Key_End);
    paint();
    press("refine-solid");
    stepSolid();
    finishSolid();
    switchSolid();
    paint();
    require(solid.trace.back().state.beads == 32 && solid.total == 20, "Refinement");
    press("solid-bath27");
    stepSolid();
    finishSolid();
    switchSolid();
    paint();
    require(solid.temperature == 27 && solid.total == 30, "Bulk temperature");
    saveSolid(tmp.filePath("solid.csv"));
    saveSolid(tmp.filePath("solid.xyz"), true);
    require(QFile(tmp.filePath("solid.csv")).size() > 510 && QFile(tmp.filePath("solid.xyz")).size() > 3100,
            "Bulk exports");
    saveQuantum(tmp.filePath("solid.axq"));
    auto intact = solid.trace.back().state;
    key(Qt::Key_Escape);
    paint();
    require(!solid.visible && ground.visible, "Preserve projected cluster");
    key(Qt::Key_Escape);
    require(!ground.visible && s.domains == 4, "preserve parent after projection");
    resize(1060, 730);
    open(tmp.filePath("solid.axq"));
    paint();
    require(solid.visible && solid.trace.back().state.bragg == intact.bragg && !solid.running, "Reopen AXQ");
    key(Qt::Key_Return);
    paint();
    require(solid.inside, "Quantum-only file can resolve H2");
    key(Qt::Key_Escape);
    paint();
    press("cryo-pause");
    stepSolid();
    finishSolid();
    switchSolid();
    paint();
    require(solid.trace.back().state.sweeps == intact.sweeps + 10, "Continue quantum sample");
    key(Qt::Key_P);
    stepSolid();
    finishSolid();
    switchSolid();
    paint();
    require(solid.volumePlot && solid.temperature == 12 && solid.trace.back().target == .101325 &&
                solid.trace.back().state.beads == 64 && solid.trace.back().molar() > 17,
            "NPT cooling");
    applyPressure(10);
    stepSolid();
    finishSolid();
    switchSolid();
    paint();
    require(solid.trace.back().target == 10 && solid.temperature == 12,
            "Pressure without temperature change");
    applyPressure(-1);
    stepSolid();
    finishSolid();
    switchSolid();
    paint();
    require(solid.trace.back().target < 0 &&
                solid.trace.back().state.box == solid.trace[solid.trace.size() - 2].state.box,
            "Fixed volume");
    key(Qt::Key_Home);
    paint();
    require(solid.trace.back().state.bragg == intact.bragg, "Reset AXQ");
    key(Qt::Key_Escape);
    paint();
    press("origin");
    resize(1060, 730);
    paint();
    require(origin.visible && !origin.gas.atoms, "initial plasma");
    press("event");
    auto first = paint();
    key(Qt::Key_Right);
    require(origin.gas.atoms == 2 && first != paint(), "next event");
    for (int i = 0; i < 6; i++)
        key(Qt::Key_Right);
    auto h = paint();
    require(origin.gas.atoms == 8, "recombination");
    press("uv");
    press("source0");
    key(Qt::Key_Right);
    require(origin.gas.atoms == 8, "subthreshold UV");
    press("source2");
    key(Qt::Key_Right);
    paint();
    require(origin.gas.atoms == 7 && origin.gas.absorbed == 1, "UV absorption");
    press("uv");
    key(Qt::Key_Right);
    paint();
    saveOrigin(tmp.filePath("photon.csv"));
    require(QFile(tmp.filePath("photon.csv")).size() > 500, "photon record");
    press("confine");
    paint();
    require(s.count == 8 && !s.domains && playing && origin.sequence && !origin.visible,
            "inventory transfer");
    key(Qt::Key_Space);
    require(!playing && origin.sequence, "pause thermal sequence");
    key(Qt::Key_Space);
    require(playing && origin.sequence, "resume thermal sequence");
    key(Qt::Key_0);
    paint();
    press("restart-origin");
    require(!origin.gas.atoms, "reset plasma");
    key(Qt::Key_Escape);
    require(!origin.visible, "leave plasma");
    require(fatal.isEmpty(), fatal);
    std::printf("Matter: live widgets, scrubbing, brush, replay, quiz, Vulkan and save/load OK\n");
    return 0;
}
} // namespace matter
