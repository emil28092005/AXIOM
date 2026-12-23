"""Check the game -> motion -> PIMC -> acoustic medium transfer on installed data."""
from pathlib import Path
import tempfile
import sys
import json

root = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(root/'matter'/name) for name in ('python', 'examples')]
from axiom import Motion, Cryo
from create import continue_motion
from journal import Journal
from audit import audit, motion_input, frames, check

samples = root/'sample/matter'
feedback = samples/'feedback'
check((samples/'impulse/shot-0.axk').read_bytes() == (feedback/'input.axk').read_bytes(),
      'Different game snapshot')
audit(feedback)
with Motion.load(feedback/'input.axk') as a, Cryo.load(feedback/'material/expanded.axq') as b:
    check(a.frame.time == 120 and b.config.temperature == 4.2, 'Expected 120 fs -> 4.2 K')
    check(list(a.frame.proton) == list(b.sample.proton) and list(a.frame.electron) == list(b.sample.electron),
          'Game identities changed')
    check(b.sample.bragg > .35 and b.sample.q6 > .35, 'Lost order')
    check(b.checkpoint() != (samples/'connected/material/expanded.axq').read_bytes(), 'Original reused')

# The same transition must work from a dense state, an expanded state
# and an already conditioned motion state. Resume must be deterministic.
plan = json.loads((feedback/'plan.json').read_text())
for source in (samples/'recast/drive/exercise.axk', samples/'recast/drive/repacked.axk',
               samples/'impulse/shot-0.axk'):
    with tempfile.TemporaryDirectory() as work:
        folder = Path(work)
        (folder/'input.axk').write_bytes(source.read_bytes())
        continue_motion(folder, 975, Journal(folder))
        motion_input(folder, plan)
        saved = frames(folder, 7)
        continue_motion(folder, 975, Journal(folder))
        check(saved == frames(folder, 7), 'Resume changed the motion samples')
        if source.name.startswith('shot-'):
            for artifact in ('prepared.axk','input.axq'):
                check((folder/artifact).read_bytes() == (feedback/artifact).read_bytes(), artifact)
        # Replacing a completed input must not overwrite an existing projection.
        original = (folder/'input.axq').read_bytes()
        (folder/'prepared.axk').write_bytes(b'invalid')
        try:
            continue_motion(folder, 975, Journal(folder))
        except ValueError as exc:
            check('Cannot resume' in str(exc), 'Wrong resume error')
        else:
            raise ValueError('Silently accepted a conflicting prepared state')
        check(original == (folder/'input.axq').read_bytes(), 'Projection overwritten')
print('Game feedback, expanded, compressed and resumed trajectories passed')
