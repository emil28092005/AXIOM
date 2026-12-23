"""Round-trip a classical action sequence between SDK and the interactive lab."""
import csv
from pathlib import Path
import tempfile
import sys

project=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(project/'matter/examples'))
from recast import drive, Cryo
from audit import audit

base=project/'sample/matter'
src=base/'connected/material/expanded.axq'
out=base/'recast'
with tempfile.TemporaryDirectory() as tmp:
    folder=Path(tmp)/'действия'
    drive(src,folder,out)
    if (folder/'trajectory.csv').read_bytes()!=(out/'drive/trajectory.csv').read_bytes():
        raise ValueError('Mismatch in gameplay records')
with Cryo.load(src) as a,Cryo.load(out/'material/expanded.axq') as b:
    if list(a.sample.proton)!=list(b.sample.proton) or list(a.sample.electron)!=list(b.sample.electron):
        raise ValueError('Labels changed after recovery')
    if a.checkpoint()==b.checkpoint() or b.sample.bragg<=.35 or b.sample.q6<=.35:
        raise ValueError('No new ordered sample')
audit(out)
