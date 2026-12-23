// Both workbenches stay alive so changing scale does not lose a trajectory.
// The heavyweight electronic solvers are created only on first use.
class AxiomHost {
    bool live;
    std::unique_ptr<Lab> atomic;
    std::unique_ptr<matter::Window> bulk;
    std::unique_ptr<chem::Workshop> previous;
    std::optional<matter::Cluster> fragment;
    void change(QWidget &from, QWidget &to) {
        if (!live) {
            to.resize(from.size());
            return;
        }
        to.resize(from.size());
        if (from.isMaximized())
            to.showMaximized();
        else
            to.showNormal();
        from.hide();
        to.raise();
        to.activateWindow();
        to.setFocus();
    }
    void inspect(const matter::Snapshot &data, int index) {
        auto &l = lab();
        if (index < 0 || index >= int(data.s.count))
            return;
        if (data.c.material == AX_WATER) {
            auto local = matter::Cluster::expand(data, index);
            auto view = std::make_unique<chem::Workshop>();
            if (!view->apply({local.atoms, 0, "Фрагмент капли", 2}, false))
                throw std::runtime_error(view->message.toStdString());
            view->lens.fit(view->atoms);
            view->graph = false;
            view->labels = false;
            view->tell("Ориентации приближённые. Возврат через «Материя».");
            if (l.studio)
                l.studio->stop();
            previous = std::move(l.studio);
            l.studio = std::move(view);
            fragment = std::move(local);
            l.fragmentOpen = true;
            l.setPage(4);
            l.stRefresh();
        } else if (data.c.material == AX_HYDROGEN) {
            auto id = data.bodies[index].id;
            double r = 0;
            for (auto &b : data.pairs)
                if (b.bound && (id == b.first || id == b.second)) {
                    r = b.distance;
                    break;
                }
            if (r > 0) {
                l.setPage(2);
                l.h.triplet = false;
                l.setQuality(true);
                l.h.place(r);
                l.notify("Расстояние из образца   ·   " + number(r, 4) + " Å");
                l.redrawQ();
            } else {
                l.setPage(1);
                l.setOrbital(1);
                l.notify("Изолированный атом   ·   1s");
            }
        }
        change(matterWindow(), l);
    }
    void goBack(int action) {
        auto &l = lab();
        auto &w = matterWindow();
        if (action) {
            if (l.page == 4 && fragment) {
                l.studio->stop();
                w.applyCluster(fragment->collapse(*l.studio));
            } else if (l.page == 4) {
                auto &work = *l.studio;
                work.stop();
                bool hydrogen = !work.atoms.empty() && std::all_of(work.atoms.begin(), work.atoms.end(),
                                                                   [](const auto &a) { return a.z() == 1; });
                if (hydrogen) {
                    chem::V center{};
                    for (auto &a : work.atoms)
                        center = center + a.r;
                    center = center / double(work.atoms.size());
                    std::vector<ax_body> sites;
                    for (auto &a : work.atoms) {
                        if (a.type != work.atoms.front().type)
                            throw std::runtime_error("Используйте одинаковые изотопы H.");
                        auto p = a.r - center;
                        ax_body b{};
                        b.position = {p[0], p[1], p[2]};
                        b.velocity = {a.v[0], a.v[1], a.v[2]};
                        sites.push_back(b);
                    }
                    w.hydrogenSites(work.atoms[0].mass(), sites);
                } else
                    w.fromWater(matter::waterMass(work.atoms, work.surface), chem::formula(work.atoms));
            } else if (l.page == 1)
                w.fromHydrogen(chem::elements[0].mass);
            else if (l.page == 2) {
                if (l.h.triplet || l.twin)
                    throw std::runtime_error("Выберите отдельную синглетную пару H₂.");
                std::vector<ax_body> pair(2);
                for (int i = 0; i < 2; i++) {
                    pair[i].position.x = (i - .5) * l.h.r;
                    pair[i].velocity.x = (i - .5) * l.h.velocity;
                }
                w.hydrogenSites(chem::elements[0].mass, pair);
            }
        }
        if (fragment) {
            l.studio = std::move(previous);
            fragment.reset();
            l.fragmentOpen = false;
            if (l.page == 4 && !l.studio)
                l.studio = std::make_unique<chem::Workshop>();
            l.stRefresh();
        }
        change(l, w);
    }

  public:
    explicit AxiomHost(bool interactive) : live(interactive) {}
    Lab &lab() {
        if (!atomic) {
            atomic = std::make_unique<Lab>(live);
            atomic->toMatter = [this](int action) {
                try {
                    goBack(action);
                } catch (const std::exception &e) {
                    if (!live)
                        throw;
                    if (atomic->page == 4)
                        atomic->studio->tell(QString::fromUtf8(e.what()));
                    else
                        atomic->notify(QString::fromUtf8(e.what()));
                }
            };
        }
        return *atomic;
    }
    matter::Window &matterWindow() {
        if (!bulk) {
            bulk = std::make_unique<matter::Window>(live);
            bulk->laboratory = [this](int page) {
                auto &l = lab();
                l.setPage(page);
                change(*bulk, l);
            };
            bulk->inspect = [this](const matter::Snapshot &s, int i) { inspect(s, i); };
        }
        return *bulk;
    }
    int bridge(QString dir) {
        auto &w = matterWindow();
        w.resize(1400, 890);
        auto &l = lab();
        l.resize(w.size());
        l.setPage(4);
        auto capture = [&](QWidget &source, QString name) {
            if (!dir.isEmpty() && !source.grab().save(dir + "/" + name + ".png"))
                throw std::runtime_error("PNG failed");
        };
        auto verify = [](bool pass, const char *reason) {
            if (!pass)
                throw std::runtime_error(reason);
        };
        w.sample("water", true);
        auto &s = w.sampleState();
        int at = 0;
        for (int i = 0; i < int(s.s.count); i++)
            if (s.bodies[i].neighbors > s.bodies[at].neighbors)
                at = i;
        w.selectSite(int(s.bodies[at].id));
        capture(w, "07-water-site");
        auto old = l.studio.get();
        inspect(s, at);
        verify(l.fragmentOpen && l.studio->count() == 15, "Expand 5 water molecules");
        l.studio->message.clear();
        capture(l, "08-local-atoms");
        auto &temp = *l.studio;
        temp.labels = false;
        temp.tab = 1;
        l.stRefresh();
        capture(l, "09-local-density");
        temp.tab = 0;
        double time = s.s.time;
        goBack(1);
        verify(!l.fragmentOpen && l.studio.get() == old && time == s.s.time && s.s.count == 256,
               "Return with original workshop");
        l.studio->load(1);
        goBack(1);
        verify(s.s.count == 256 && s.c.material == AX_WATER, "Replicate H2O");
        w.sample("hydrogen", true);
        inspect(s, 0);
        verify(l.page == 2 && std::abs(l.h.r - s.pairs.at(2).distance) < 1.e-6, "Inspect H2");
        capture(l, "10-h2-fci");
        goBack(1);
        verify(s.c.material == AX_HYDROGEN && s.s.count == 2 && s.s.domains == 1, "Pair transfer");
        l.setPage(1);
        goBack(1);
        verify(s.s.count == 8 && !s.s.domains, "Fresh H atoms");
        std::puts("Scale transitions: H + H, H2, H2O copies, reversible local water fragment OK");
        return 0;
    }
};
