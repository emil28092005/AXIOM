from pathlib import Path
import math
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
import axiom as ax


def fails(fn, exception=ax.AxiomError):
    try:
        fn()
    except exception:
        return
    raise AssertionError('Expected rejection')


def test(path):
    with ax.Wave(89, 180) as w:
        w.disk(42, 48, 5)
        fails(lambda: w.pulse(43, 48))
        w.pulse(80, 48)
        assert w.stats.energy_J_m > 0
        assert max(w.advance(180, (112, 48))) > 10
        w.advance(40)
        assert w.stats.steps == 220
        assert w.field()[1][42+48*224] == 1
        w.reset(True)
        assert not any(w.field()[0]) and not any(w.field()[1])
    fails(lambda: ax.Wave(90, 200, dt_us=7))
    assert ax.Material.ARGON == 0
    config = ax.defaults(ax.Material.ARGON, ax.Layout.CRYSTAL, 96, seed=395)
    fails(lambda: ax.defaults(count=-1), ValueError)
    with ax.World(config) as w:
        assert w.stats.count == 96
        old = w.checkpoint()
        w.bath(90, 300)
        w.step(175)
        p = w.bodies()
        assert len(w.rdf()) == 128 and max(v for _, v in w.rdf()) > 0
        # A detached array is free to mutate without writing to the world.
        p[0].position.x += .03
        assert p[0].position.x != w.bodies()[0].position.x
        w.update([p[0]])
        assert p[0].position.x == w.bodies()[0].position.x
        saved = w.checkpoint()
        fails(lambda: w.update([p[0], p[0]]))
        assert saved == w.checkpoint()
        m = ax.Recording('Проверка Python')
        m.append(w)
        w.step(4)
        m.append(w)
        m.save(path / 'py.axr')
        assert len(m) == 2 and (path / 'py.axr').read_bytes()[:8] == b'AXR1\r\n\x1a\n'
        w.save(path / 'py.axm')
        with ax.World.load(path / 'py.axm') as other:
            assert w.checkpoint() == other.checkpoint()
        w.restore(old)
        fails(lambda: m.append(w), ValueError)
        assert w.brush(ax.Tool.PUSH, (0,0,0), w.config.box, .00001, (1,0,0)) == 96
        w.replace([ax.Body(position=ax.Vec(1,2,3))])
        assert w.stats.time == 0 and w.stats.count == 1
        w.resize(50)
        assert math.isfinite(w.stats.balance)
    fails(w.step, RuntimeError)
    p = ax.Plasma()
    assert abs(p.rates.alpha_cm3_s/1.58e-13 - 1) < .001
    fails(p.confine)
    events = [p.event() for _ in range(8)]
    assert p.event() is None
    assert {t.electron for t in events} == set(range(1, 9))
    with p.confine() as w:
        assert not w.pairs() and len(w.pairs(False)) == 28
        w.bath(300,7)
        w.step(15500)
        assert len(w.pairs()) == 4
        with w.ground(population=96) as q:
            e = q.run(18)
            assert abs(e.mean_K+27.59) < 1 and abs(sum(q.distances())-1) < 1.e-10
            assert sorted(e.proton) == list(range(1,9))
        fails(q.run, RuntimeError)
        fails(lambda: ax.Cryo(worlds=[w]*8))
        fails(lambda: ax.Cryo(worlds=[w]), ValueError)
    with ax.Cryo(21,8,.0315,7,True) as sample:
        assert sample.sample.bragg > .9999
        assert .57 < sample.sample.q6 < .58
        sample.step(10)
        before = sample.paths()
        sample.refine()
        assert list(before[-1][3]) == list(sample.paths()[-1][6])
        assert sample.sample.beads == 16 and sample.sample.sweeps == 0
        assert sample.scatter([(0,0,0)]) == [1.0]
        peaks = sample.scatter([(2,y,z) for y in (-2,2) for z in (-2,2)])
        assert abs(sample.sample.bragg-sum(peaks)/4) < 1.e-12
        pos, neg = sample.scatter([(.4,-2,2.1), (-.4,2,-2.1)])
        assert 0 < pos == neg < 1
        fails(lambda: sample.scatter([(1,2,float('nan'))]))
        sample.save(path/'test.axq')
        with ax.Cryo.load(path/'test.axq') as copy:
            assert copy.checkpoint() == sample.checkpoint()
            copy.step(12)
            sample.step(12)
            assert copy.checkpoint() == sample.checkpoint()
            fails(lambda: ax.Cryo.from_checkpoint(copy.checkpoint()[:-2]))
        sample.bath(60)
        fails(lambda: sample.bath(0))
        initial = sample.checkpoint()
        fails(lambda: sample.isobaric(0))
        fails(lambda: sample.isobaric(1, pressure=float('nan')))
        assert sample.checkpoint() == initial
        sample.reseed(63)
        assert sample.config.seed == 63
        volume = sample.isobaric(25, pressure=10)
        assert 32/.034 <= volume.mean_volume_A3 <= 32/.018
        assert volume.accepted > 0 and volume.variance_volume_A6 > 0
        with ax.Cryo.from_checkpoint(initial) as other:
            other.reseed(63)
            other.isobaric(25, pressure=10)
            assert sample.checkpoint() == other.checkpoint()
    fails(lambda: ax.Cryo(beads=12))
    fails(sample.paths, RuntimeError)


with tempfile.TemporaryDirectory() as work:
    test(Path(work))
