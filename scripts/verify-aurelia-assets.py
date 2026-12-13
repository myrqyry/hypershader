"""Deterministic checks for original Aurelia source effects."""
from pathlib import Path
import re
root=Path(__file__).resolve().parents[1]
folder=root/'data/shaders/root/aurelia'
names=('aurora','nebula','eclipse','cloudscape','horizon')
for name in names:
    path=folder/f'source.aurelia_{name}.effect'
    assert path.is_file(), f'Missing {path.name}'
    text=path.read_text()
    assert 'technique Draw' in text and 'aurelia.glsl' in text
    assert 'uniform texture2d image' not in text, 'Procedural sources must not sample camera pixels'
    controls=[line for line in text.splitlines() if re.match(r'uniform float[3]? (?!hs_|ViewProj)\w+;',line)]
    assert len(controls)>=10, (name,len(controls))
    for line in controls:
        assert all(x in line for x in ('@default','@label','@group')),line
        if line.startswith('uniform float '):
            assert all(x in line for x in ('@min','@max','@step')),line
print('AURELIA_ASSETS PASS=1')
