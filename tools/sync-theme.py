#!/usr/bin/env python3
"""Generate the QML palette from the pinned upstream snapshots (no network)."""
import argparse
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--check', action='store_true')
args = parser.parse_args()

provenance = json.loads((ROOT / 'data/theme/upstream.json').read_text(encoding='utf-8'))
for path, expected in provenance['files'].items():
    actual = hashlib.sha256((ROOT / path).read_bytes()).hexdigest()
    if actual != expected:
        raise SystemExit(f'Upstream snapshot changed: {path}; review and update provenance')

output = '// Generated from data/theme/colors.*.json by tools/sync-theme.py.\n.pragma library\n'
for mode in ('light', 'dark'):
    palette = json.loads((ROOT / f'data/theme/colors.{mode}.json').read_text(encoding='utf-8'))
    output += f'var {mode} = ' + json.dumps(palette, ensure_ascii=False, indent=2) + ';\n'

target = ROOT / 'src/ui/qml/components/Palettes.js'
if args.check:
    if not target.exists() or target.read_text(encoding='utf-8') != output:
        raise SystemExit('QML palette is stale; run python3 tools/sync-theme.py')
    print('Theme synchronization check passed successfully.')
else:
    target.write_text(output, encoding='utf-8')
    print(f'Updated {target.relative_to(ROOT)} successfully.')
