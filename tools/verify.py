#!/usr/bin/env python3
"""Re-render archived RM-4 fixtures using this standalone library.
Original capture bytes remain in the user's separate research archive."""
import argparse
import csv
import hashlib
import pathlib
import subprocess
import sys

ap = argparse.ArgumentParser()
ap.add_argument('research', type=pathlib.Path, help='extracted Nokia_S30_Audio directory')
ap.add_argument('--build', default='build')
ap.add_argument('--mono', action='store_true', help='compare native samples (second word of each interpolated pair)')
args = ap.parse_args()
root = args.research.resolve()
repo = pathlib.Path(__file__).resolve().parents[1]
render = repo / args.build / 'render'
nrt = repo / args.build / 'nrtrend'
passed = total = words = 0

def native(raw):
    if not args.mono:
        return raw
    return b''.join(raw[i+2:i+4] for i in range(0,len(raw),4))

def check(label, cmd, expected):
    global passed, total, words
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30)
    actual = p.stdout
    total += 1
    ok = p.returncode == 0 and actual == expected
    print(f'{label}: {"PASS" if ok else "FAIL"} {len(actual)//2} words, SHA256 {hashlib.sha256(actual).hexdigest()}')
    passed += ok
    if ok:
        words += len(actual)//2

for row in csv.DictReader((root/'validation/2300-pcm-comparison.csv').open()):
    if row['exact'] != 'True':
        print(f'{row["fixture"]}: SKIP (no complete original reference)')
        continue
    fixture = next((root/'assets').rglob(row['fixture']))
    ref = (root/'validation'/ (row['reference']+'.raw')).read_bytes()
    check(row['reference'], [render,fixture,row['voices']], native(ref))
for row in csv.DictReader((root/'validation/2300-part-comparison.csv').open()):
    filename = '2300-part-{}-{}-{}-original.raw'.format(row['instrument'],row['volume'],row['transpose'])
    ref = (root/'validation'/filename).read_bytes()
    check(filename,[render,root/'validation/2300-part.mid','6',row['instrument'],row['volume'],row['transpose']],native(ref))
check('2300 NRT native wrapper',[nrt],native((root/'validation/nrt/2300-native-wrapper-original.raw').read_bytes()))
print(f'{passed}/{total} exact, {words} PCM words')
sys.exit(passed != total)
