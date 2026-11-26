#!/usr/bin/env python3
"""Synthetic bytecode coverage against independent RM-4 instruction traces.

No original firmware is distributed here. With --firmware, regenerate the
reference using the original interpreter and original FIFO implementation.
Without it, compare against the previously captured original event records.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'research'))
from tone_oracle import SHA, trace

ARCHIVE = ROOT / 'tests/reference/tone_extended.json'


def cases():
    def case(name, payload, **kw):
        return dict(name=name, payload=bytes.fromhex(payload).hex(),
                    **kw)
    yield case('slot configuration and flags', '00 01 ab 02 fd 70 02 0c 0f 71 02 10 72 02 0b')
    yield case('gain increment immediate and saturation', '08 00 70 02 '*7+'0b')
    yield case('gain countdown reload', '08 02 70 02 08 03 70 02 08 01 70 02 08 04 70 02 08 00 70 02 0b')
    yield case('gain sentinel FF', '08 ff 70 02 08 00 70 02 09 71 02 0b')
    yield case('gain ramp and step counter interaction', '09 08 02 70 ff 08 02 70 ff 08 02 70 ff 08 02 70 ff 0b')
    yield case('F2 ramp at maximum', '09 70 ff 71 ff 72 ff 73 ff 0b', mode=242, volume=9)
    yield case('F2 ramp below maximum', '09 70 ff 71 ff 72 ff 73 ff 0b', mode=242, volume=5)
    yield case('DSP explicit and mode-default commands', '04 ff 02 70 02 04 42 00 71 02 0b')
    yield case('DSP request in alternate mode', '04 ff 01 aa 03 0b', mode=242)
    yield case('wait on empty FIFO', '0d 0e 70 02 0b')
    yield case('wait and resume', '0d 0e 70 02 0b', resume=[242])
    yield case('FIFO ready without wait', '0d 0e 70 02 0b', fifo=[242])
    yield case('conditional repeat empty', '70 02 0e 71 02 0b', passes=2)
    yield case('conditional repeat populated', '70 02 0e 71 02 0b', passes=2, fifo=[242, 241])
    yield case('ordinary pass with trailing notes', '01 22 70 02 07 71 02 0b', passes=2)
    yield case('zero-duration note followed by timed note', '70 00 71 02 0b')
    yield case('F0 suppresses physical routing', '70 02 aa 03 0b', mode=240)
    # Cover every opcode dispatched as a note, including the unusual signed
    # aliases, the entire positive NRT ID range and AA's special mode path.
    notes = bytes(y for x in [3, *range(0x11, 0xa9), 0xaa] for y in (x, 1)) + b'\x0b'
    for scale in (1, 3, 10):
        yield case('full note opcode sweep scale '+str(scale), notes.hex(), scale=scale)


def original(rom, case):
    return trace(rom, bytes.fromhex(case['payload']),
                 passes=case.get('passes', 1), scale=case.get('scale', 10),
                 mode=case.get('mode', 241), volume=case.get('volume', 5),
                 extension=case)


def portable(exe, case, path):
    path.write_bytes(bytes.fromhex(case['payload']))
    args = [case.get('passes', 1), case.get('scale', 10), case.get('mode', 241),
            case.get('volume', 5), (case.get('resume') or [256])[0], *case.get('fifo', [])]
    result = subprocess.check_output([exe, path, *map(str, args)], text=True, timeout=10)
    return [list(map(int, row.split(','))) for row in result.splitlines()]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--build', default='build')
    p.add_argument('--firmware', type=Path)
    p.add_argument('--capture', action='store_true', help='write fresh original traces after successful comparison')
    a = p.parse_args()
    rom = a.firmware.read_bytes() if a.firmware else None
    if rom is not None and hashlib.sha256(rom).hexdigest() != SHA:
        p.error('incorrect decoded MCU image')
    if a.capture and rom is None:
        p.error('--capture requires --firmware')
    fixtures = list(cases())
    if a.capture:
        archive = {'firmware_sha256': SHA, 'cases': []}
    else:
        archive = json.loads(ARCHIVE.read_text())
        assert archive['firmware_sha256'] == SHA
        assert [x['case'] for x in archive['cases']] == fixtures
    total = instructions = 0
    exe = ROOT / a.build / 'toneext'
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / 'probe.tone'
        for i, case in enumerate(fixtures):
            if a.capture:
                expected = original(rom, case)
                archive['cases'].append(dict(case=case, trace=expected))
            else:
                expected = archive['cases'][i]['trace']
                if rom is not None:
                    assert original(rom, case) == expected, (case['name'], 'original changed')
            actual = portable(exe, case, path)
            if actual != expected['extended']:
                for x,y in zip(actual,expected['extended']):
                    if x!=y:raise AssertionError((case['name'],x,y))
                raise AssertionError((case['name'],len(actual),len(expected['extended'])))
            total += len(actual)
            instructions += expected['steps']
            print(case['name'], 'PASS', len(actual), 'events')
        # Reserved positive opcodes stop the firmware; the safe reader reports
        # malformed input. Test all of them separately, not as note aliases.
        for op in [0xa9, *range(0xab, 256)]:
            case = dict(payload=bytes([op, 1, 0x70, 1, 0x0b]).hex())
            path.write_bytes(bytes.fromhex(case['payload']))
            result = subprocess.run([exe, path, '1','10','241','5','256'],capture_output=True,timeout=10)
            assert result.returncode == 2 and not result.stdout, hex(op)
            if rom is not None:
                ref = original(rom, case)
                assert not ref['extended'] and not ref['events'] and ref['timestamp']==0, hex(op)
        print('PASS: 86 reserved opcodes rejected (original stops playback)')
    if a.capture:
        ARCHIVE.write_text(json.dumps(archive, separators=(',', ':'))+'\n')
    print(f'PASS: {len(fixtures)} synthetic streams, {total} exact interface events, {instructions} original instructions in captures')
    print('Scope: original single-slot decoder, nominal timestamps, gain and FIFO; DSP/peripheral calls remain external.')


if __name__ == '__main__':
    main()
