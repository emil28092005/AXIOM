"""Exercise the standalone command with no templates, using a fresh folder."""
from pathlib import Path
import tempfile
import sys
import subprocess
import json

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / 'новый образец'
    cmd = [sys.executable, '-B', str(root / 'examples' / 'forge.py'), str(path), '--verify']
    subprocess.run(cmd, check=True)
    data = json.loads((path/'summary.json').read_text())
    assert data['protons'] == data['electrons'] == data['photons'] == 64
    assert data['molecules'] == 32 and abs(data['radiation_eV']-926.290346) < .001
    assert len(list((path/'feed').glob('*.axm'))) == 8
    assert (path/'hydrogen.axr').read_bytes()[:8] == b'AXR1\r\n\x1a\n'
    saved = (path/'crystal.axq').read_bytes()
    assert len(saved) == 12892
    assert subprocess.run(cmd, stderr=subprocess.PIPE).returncode != 0
    assert (path/'crystal.axq').read_bytes() == saved
    # When bundled with the GUI compare all three checkpoint files.
    ref = root.parent / 'sample' / 'matter'
    if (ref/'crystal.axq').is_file():
        for name in ('crystal.axq','random.axq','heated.axq'):
            assert (ref/name).read_bytes() == (path/name).read_bytes(), name
