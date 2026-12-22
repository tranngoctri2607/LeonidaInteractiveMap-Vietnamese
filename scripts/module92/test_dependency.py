#!/usr/bin/env python3
"""Offline regression checks, including safe tamper cases in a temporary copy."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
script = root / 'scripts/module92/verify_dependency.py'
subprocess.run([sys.executable, str(script)], check=True)
with tempfile.TemporaryDirectory() as tmp:
    target = Path(tmp)
    for directory in ('third_party', 'installer'):
        shutil.copytree(root / directory, target / directory)
    (target / 'native-overlay/src').mkdir(parents=True)
    shutil.copy2(root / 'native-overlay/src/vicehook_dyn.cpp', target / 'native-overlay/src')
    for relative in ('third_party/vicehook/ViceHook.dll', 'third_party/vicehook/NOTICE.md', 'third_party/vicehook/vicehook-bundle.json', 'installer/manifest.json'):
        p = target / relative
        original = p.read_bytes()
        p.write_bytes(original.replace(b'0.29.2', b'0.29.1', 1) if relative.endswith('manifest.json') else original + b'\0')
        result = subprocess.run([sys.executable, str(script), '--root', str(target)], capture_output=True, text=True)
        if result.returncode == 0:
            raise SystemExit('FAIL: tampered file accepted: ' + relative)
        print('PASS tamper rejection:', relative, '(' + result.stderr.strip() + ')')
        p.write_bytes(original)
    subprocess.run([sys.executable, str(script), '--root', str(target)], check=True)
print('PASS all dependency regression checks')
