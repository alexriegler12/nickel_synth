#!/usr/bin/env python3
"""Compare portable event traces with independent original ARM execution."""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'research'))
from tone_oracle import SHA, trace


def rows(exe, option, path, passes, scale):
    out = subprocess.check_output([exe, option, str(passes), str(scale), path], text=True, timeout=10)
    return [list(map(int, line.split(','))) for line in out.splitlines()]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--build', default='build')
    ap.add_argument('--firmware', type=Path, help='regenerate both route profiles from exact MCU image')
    a = ap.parse_args()
    archive = json.loads(gzip.decompress((ROOT/'tests/reference/tone_traces.json.gz').read_bytes()))
    assert archive['firmware_sha256'] == SHA
    rom = a.firmware.read_bytes() if a.firmware else None
    if rom is not None and hashlib.sha256(rom).hexdigest() != SHA:
        ap.error('wrong decoded RM-4 MCU SHA-256')
    exe = ROOT/a.build/'toneplay'
    count = notes = instructions = 0
    for case in archive['cases']:
        p = ROOT/'ringtones/Tone candidates'/case['name']
        data = p.read_bytes()
        assert hashlib.sha256(data).hexdigest() == case['sha256']
        passes, scale = case['passes'], case['scale']
        schedule = rows(exe, '--schedule', p, passes, scale)
        events = rows(exe, '--notes', p, passes, scale)
        for route, expected in case['routes'].items():
            if rom is not None:
                fresh = trace(rom, data, passes=passes, route_index=int(route), scale=scale)
                assert fresh == expected, (case['name'], route, 'fresh oracle differs')
            assert schedule == expected['schedule'], (case['name'], route, 'schedule')
            assert events == expected['events'], (case['name'], route, 'notes/gain')
            assert sum(x[3]*5 for x in events) == expected['timestamp']
            assert all(x[2] == ('arm' if route == '0' else 'dsp') for x in expected['routes'])
            count += 1
            notes += len(events)
            instructions += expected['steps']
        print(f"{case['name']} passes={passes} scale={scale}: PASS {len(schedule)} scheduled events", flush=True)
    print(f'PASS: {count} route-profile comparisons, {notes} note/rest comparisons, {instructions} original instructions in captures')
    print('Scope: nominal schedule, discrete gain state, raw controls; not physical output or handset PCM.')


if __name__ == '__main__':
    main()
