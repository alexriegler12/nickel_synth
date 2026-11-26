#!/usr/bin/env python3
"""Verify resource hashes, independent grammar expansion and preview playback."""
import argparse
import csv
import hashlib
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

def expand(data):
    # Independent recursive expansion (the C implementation uses one repeat counter).
    assert data[:4] == bytes([0,2,252,9])
    def block(pos, nested):
        out = []
        while pos < len(data):
            op = data[pos]; pos += 1
            if op == 5:
                count = data[pos]; pos += 1
                assert count
                child, pos = block(pos, True)
                out.extend(child * count)
            elif op == 6:
                assert nested
                return out, pos
            elif op == 7:
                assert not nested and data[pos:] == b'\x0b'
                return out, pos+1
            elif op == 9:
                out.append((1,op,0))
            else:
                assert op == 10 or op == 64 or 110 <= op <= 168
                out.append((1 if op==10 else 3 if op==64 else 2,op,data[pos]))
                pos += 1
        raise ValueError('missing terminator')
    events, pos = block(4, False)
    assert pos == len(data)
    return [(1,9,0)]+events

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--build',default='build');a=ap.parse_args()
    exe=ROOT/a.build/'toneplay'; render=ROOT/a.build/'render'
    rows=list(csv.DictReader((ROOT/'ringtones/manifest.csv').open()))
    assert len(rows)==36
    print('name,kind,events,preview_samples,sha256')
    counts={'midi':0,'tone':0}
    for row in rows:
        p=ROOT/row['repository_path'];data=p.read_bytes()
        assert hashlib.sha256(data).hexdigest()==row['sha256']
        if p.suffix=='.mid':
            pcm=subprocess.check_output([render,p,'6'],timeout=60)
            assert len(pcm)>0 and any(pcm)
            counts['midi']+=1
            print(f'{row["name"]},MIDI,,{len(pcm)//2},{hashlib.sha256(pcm).hexdigest()}')
        else:
            expected=expand(data)
            actual=[tuple(map(int,line.split(','))) for line in subprocess.check_output([exe,'--events',p],text=True,timeout=10).splitlines()]
            assert actual==expected and any(e[0]==2 for e in actual)
            pcm=subprocess.check_output([exe,p],timeout=60)
            assert len(pcm)==(100+5*sum(e[2] for e in actual if e[0] in (2,3)))*40*2 and any(pcm)
            counts['tone']+=1
            print(f'{row["name"]},legacy-tone,{len(actual)},{len(pcm)//2},{hashlib.sha256(pcm).hexdigest()}')
    with tempfile.TemporaryDirectory() as temp:
        bad=Path(temp)/'bad.tone'
        for suffix in (b'',b'\x05\x00\x07\x0b',b'\x06\x07\x0b',b'\x72',b'\x01\x07\x0b',b'\x07\x0b\x00'):
            bad.write_bytes(b'\x00\x02\xfc\x09'+suffix)
            assert subprocess.run([exe,'--events',bad],stdout=subprocess.DEVNULL).returncode!=0
    assert counts=={'midi':5,'tone':31}
    print('PASS: 36 resource hashes, 31 independent event expansions and audible-preview buffers, 5 MIDI renders, 6 malformed streams')

if __name__=='__main__':main()
