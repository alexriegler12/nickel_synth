#!/usr/bin/env python3
"""Compare independent archived firmware captures, or regenerate via ARMv4T."""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', default='build')
    parser.add_argument('--mono', action='store_true')
    parser.add_argument('--firmware', type=Path, help='decoded, exact RM-4 MCU; run original instructions again')
    parser.add_argument('--case', action='append', help='limit to named reference(s)')
    args = parser.parse_args()
    cases = json.loads((ROOT/'tests/reference/manifest.json').read_text())
    if args.case:
        cases = [c for c in cases if c['id'] in args.case]
        if set(args.case) != {c['id'] for c in cases}:
            parser.error('unknown case')
    passed = words = 0
    for case in cases:
        label = case['id']
        expected = gzip.decompress((ROOT/case['reference']).read_bytes())
        assert len(expected) == 2*case['words']
        assert hashlib.sha256(expected).hexdigest() == case['sha256']
        fixture = ROOT/(case['fixture'] or 'tests/fixtures/2300-part.mid')
        if args.firmware:
            with tempfile.TemporaryDirectory() as temp:
                output = Path(temp)/'original.raw'
                subprocess.run([sys.executable, str(ROOT/'research/full_2300_playback.py'), str(fixture), '--firmware', str(args.firmware.resolve()), '--output', str(output), *case['oracle']], check=True)
                if output.read_bytes() != expected:
                    raise RuntimeError(label + ': fresh original differs from archived original')
        if args.mono:
            expected = b''.join(expected[i+2:i+4] for i in range(0,len(expected),4))
        cmd = [str(ROOT/args.build/('render' if case['fixture'] else 'nrtrend'))]
        if case['fixture']:
            cmd += [str(fixture), *case['args']]
        actual = subprocess.run(cmd, check=True, stdout=subprocess.PIPE, timeout=60).stdout
        ok = actual == expected
        print(f'{label}: {"PASS" if ok else "FAIL"} {len(actual)//2} words', flush=True)
        if not ok:
            first = next((i//2 for i,(a,b) in enumerate(zip(expected,actual)) if a!=b),None)
            print(f'  first differing word: {first}; expected bytes {len(expected)}, actual {len(actual)}')
        passed += ok
        if ok: words += len(actual)//2
    print(f'{passed}/{len(cases)} exact; {words} PCM words; original source: {"fresh execution + archive" if args.firmware else "archived independent captures"}')
    return passed != len(cases)

if __name__ == '__main__':
    sys.exit(main())
