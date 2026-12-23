"""Replay Godot's impulses from the same material and verify all response samples."""
import json
import math
from pathlib import Path
import sys
from contextlib import ExitStack

base = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(base/'matter/python'))
from axiom import Cryo, Motion

root = base/'sample/matter'
folder = Path(sys.argv[1]) if len(sys.argv)>1 else root/'impulse'
sample = root/'connected/material/expanded.axq'


def check(ok, why):
    if not ok:
        raise ValueError(why)


def replay():
    check(sample.read_bytes() == (base/'ports/godot/project/connected.axq').read_bytes(),
          'Game and lab use different material')
    with Cryo.load(sample) as q, Motion.launch(q, q.config.temperature, q.config.seed) as m:
        start = m.checkpoint()
        beginning = m.frame
    used = set()
    worst = 0.
    for index in range(3):
        data = json.loads((folder/f'shot-{index}.json').read_text())
        a, b = data['source'], data['target']
        ok = 1 <= a <= 32 and 1 <= b <= 32 and a != b and a not in used and b not in used
        check(ok, 'An impulse must reach a distinct target, with three disjoint pairs')
        used.update((a,b))
        delta, measurements = data['delta_A_fs'], data['displacement_A']
        check(0 < math.hypot(*delta) <= .0260001, 'Invalid velocity change')
        check(data['duration_fs'] == 120 and len(measurements) == 121, 'Missing time points')
        with ExitStack() as stack:
            active, control = [stack.enter_context(Motion.from_checkpoint(start)) for _ in range(2)]
            active.kick(a, delta)
            peak = 0.
            for tick, observed in enumerate(measurements):
                if tick:
                    for m in (active, control):
                        m.step(4, .25)
                state, ref = active.frame, control.frame
                for f in (state, ref):
                    check(f.time == tick and f.heat == 0, 'Unexpected clock or bath')
                    peak = max(peak, abs(f.balance - beginning.balance))
                d = math.hypot(*(math.remainder(u-v,state.box) for u,v in
                                 zip(state.position[b-1], ref.position[b-1])))
                worst = max(worst, abs(d-observed))
            check(active.checkpoint() == (folder/f'shot-{index}.axk').read_bytes(),
                  'Shot state differs from the native game')
            check(peak < 1e-5 and abs(peak-data['max_residual_eV']) < 1e-12, 'Residual mismatch')
            check(data['goal_A'][0] <= d <= data['goal_A'][1], 'Outside target displacement')
            print(f'H2 {a} -> {b}, displacement at 120 fs {d:.7f} A, residual {peak:.3g} eV')
    # The game scores with Vector3 and PackedFloat32Array. The SDK keeps doubles.
    check(worst < 2e-6, 'The plotted displacements differ')
    print(f'Godot/Python, 363 samples. Max error {worst:.3g} A. All three AXK files identical.')


if __name__ == '__main__':
    replay()
