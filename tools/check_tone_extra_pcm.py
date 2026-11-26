#!/usr/bin/env python3
"""Additional digital PCM checks for unused commands on the normal ARM path."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
from check_tone_extended import ROOT, SHA, cases
from tone_pcm import run

ARCHIVE = ROOT / 'tests/reference/tone_extra_pcm.json'


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--build', default='build-mcu')
    p.add_argument('--firmware', type=Path)
    p.add_argument('--fast', type=Path)
    p.add_argument('--capture', action='store_true')
    a = p.parse_args()
    rom = a.firmware.read_bytes() if a.firmware else None
    if rom is not None and hashlib.sha256(rom).hexdigest() != SHA:
        p.error('incorrect decoded MCU image')
    if a.capture and rom is None:
        p.error('--capture requires --firmware')
    selected = list(cases())
    fixtures = selected[:5] + [selected[15]]
    if a.capture:
        archive = []
    else:
        stored = json.loads(ARCHIVE.read_text())
        assert stored['firmware_sha256'] == SHA
        archive = stored['cases']
    count = 0
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / 'probe.tone'
        for i, case in enumerate(fixtures):
            data = bytes.fromhex(case['payload'])
            path.write_bytes(data)
            pcm = subprocess.check_output([ROOT/a.build/'toneplay', '--mcu', path], timeout=30)
            if rom is not None:
                reference, meta = run(rom, data, a.fast)
                assert pcm == reference, case['name']
                row = dict(case=case, samples=len(reference)//2,
                           sha256=hashlib.sha256(reference).hexdigest(), steps=meta['steps'])
                if a.capture:
                    archive.append(row)
                else:
                    assert row == archive[i]
            row = archive[i]
            assert row['case'] == case
            assert row['samples'] == len(pcm)//2 and row['sha256'] == hashlib.sha256(pcm).hexdigest()
            count += len(pcm)//2
            print(case['name'], 'PASS', len(pcm)//2, 'samples')
    if a.capture:
        ARCHIVE.write_text(json.dumps(dict(firmware_sha256=SHA,cases=archive),indent=2)+'\n')
    print(f'PASS: {len(fixtures)} extra MCU PCM comparisons, {count} samples')


if __name__ == '__main__':
    main()
