"""Run the same settings checks against the launcher, games and XX."""
import os
import re
import sys
import subprocess
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
with tempfile.TemporaryDirectory() as tmp:
    for headers, settings in [
        (['launcher/runtime'], 'launcher/recomp-common'),
        (['shared/shaders/common', 'lib/neogecomp/runtime'], 'lib/neogecomp/recomp-common'),
        (['msxx/shade'], 'msxx/menu'),
    ]:
        exe = Path(tmp) / ('choices.exe' if os.name == 'nt' else 'choices')
        subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++17', *('-I' + h for h in headers),
                        HERE / 'choices.cpp', ROOT / settings / 'settings.cpp', '-o', exe], cwd=ROOT, check=True)
        subprocess.run([exe], check=True)
        print('PASS', headers[0])

    # An older distribution supplies the other shaders. Lola must come from this checkout.
    trial = Path(tmp) / 'trial'
    for name in ('licenses/FAAC-LGPL-2.1.txt', 'licenses/video-encoders.txt', 'engine/shaders/LICENSES.md',
                 'engine/shaders/lola-retro/lola-retro.slangp'):
        file = trial / name
        file.parent.mkdir(parents=True, exist_ok=True)
        file.touch()
    subprocess.run([sys.executable, ROOT / 'tools/export.py', 'parts', trial],
                   env={**os.environ, 'SLUG_PRIVATE': tmp}, check=True)
    bundle = Path(tmp) / 'parts/engine/shaders/lola-retro'
    preset = (bundle / 'lola-retro.slangp').read_text(encoding='utf8')
    assert 'Zoki' in (bundle / 'LICENSE.txt').read_text(encoding='utf8')
    passes = re.findall(r'^shader[0-9]+ = (.+)$', preset, re.M)
    assert len(passes) == 7
    assert 'LR_MASK_STR = 0' in preset.splitlines()
    assert 'LR_OVERSCAN = 0' in preset.splitlines()
    for name in passes:
        assert (bundle / name).is_file()
    for file in bundle.iterdir():
        for name in re.findall(r'^#include "(.+?)"', file.read_text(encoding='utf8'), re.M):
            assert (bundle / name).is_file(), name
    print('PASS exported preset and dependencies')
