#include "matter/transfer.hpp"
#include "matter/session.hpp"
#include <QCoreApplication>
#include <set>
#include <iostream>
using namespace matter;
static void test(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        Session s;
        s.openSample("water", true);
        chem::Workshop w;
        w.load(1);
        double h2o = waterMass(w.atoms, w.surface);
        test(std::abs(s.now.c.mass - h2o) < 1.e-9, "Molecule and bead mass mismatch");
        int focus = 0;
        for (int i = 1; i < int(s.now.s.count); i++)
            if (s.now.bodies[i].neighbors > s.now.bodies[focus].neighbors)
                focus = i;
        auto region = Cluster::expand(s.now, focus);
        auto copy = s.now;
        test(region.atoms.size() == 15, "Missing nearest sites");
        test(w.apply({region.atoms, 0, "preview", 2}), "Failed to evaluate expanded fragment");
        for (size_t k = 0; k < region.sites.size(); k++) {
            chem::V p{}, v{};
            for (int j = 0; j < 3; j++) {
                auto &a = w.atoms[k * 3 + j];
                p = p + a.r * a.mass();
                v = v + a.v * a.mass();
            }
            auto &b = region.sites[k];
            test((p / h2o + region.origin - chem::V(b.position.x, b.position.y, b.position.z)).norm() <
                     1.e-12,
                 "COM mismatch");
            test((v / h2o - chem::V(b.velocity.x, b.velocity.y, b.velocity.z)).norm() < 1.e-12,
                 "Velocity mismatch");
        }
        for (auto oxygen : {4, 8})
            for (int deuterium = 0; deuterium <= 2; deuterium++) {
                auto variants = copy;
                variants.c.mass = chem::elements[oxygen].mass + (2 - deuterium) * chem::elements[0].mass +
                                  deuterium * chem::elements[1].mass;
                auto micro = Cluster::expand(variants, focus, 0);
                test(micro.atoms.size() == 3 && micro.atoms[0].type == oxygen &&
                         micro.atoms[1].type + micro.atoms[2].type == deuterium,
                     "Wrong isotopologue");
            }
        auto before = s.at().bytes;
        s.updateSites(region.collapse(w));
        test(before == s.at().bytes, "Unchanged refinement does not round-trip exactly");
        chem::Geometry edit = w;
        for (int j = 0; j < 3; j++)
            edit.atoms[j].r[1] += .15;
        test(w.apply(edit), "xTB edit failed");
        auto patch = region.collapse(w);
        s.updateSites(patch);
        test(s.now.s.count == copy.s.count && s.now.s.time == copy.s.time,
             "Reintegration changed particle count or time");
        for (uint32_t i = 0; i < copy.s.count; i++) {
            const auto &a = copy.bodies[i], &b = s.now.bodies[i];
            test(a.velocity.x == b.velocity.x && a.velocity.y == b.velocity.y && a.velocity.z == b.velocity.z,
                 "Translation changed stored velocities");
            test(a.position.x == b.position.x && a.position.z == b.position.z,
                 "Patch changed another coordinate");
            test(a.id == b.id &&
                     std::abs((b.position.y - a.position.y) - (i == uint32_t(focus) ? .15 : 0.)) < 1.e-12,
                 "Patch moved an unrelated molecule");
        }
        test(std::abs(s.now.s.work - copy.s.work - (s.now.s.potential - copy.s.potential)) < 1.e-10,
             "Missing work in patch");
        auto prior = s.at().bytes;
        bool failure = false;
        try {
            s.updateSites({patch[0], patch[0]});
        } catch (...) {
            failure = true;
        }
        test(failure && prior == s.at().bytes, "Bad patch accepted");
        w.atoms[0].type = 8;
        failure = false;
        try {
            region.collapse(w);
        } catch (...) {
            failure = true;
        }
        test(failure, "Changed isotope accepted");
        s.step(200);
        std::cout << "Water 256 sites -> expand 5 to 15 nuclei -> xTB -> 256, one edited site, work "
                  << s.now.s.work << " eV\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
