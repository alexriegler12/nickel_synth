#!/usr/bin/env python3
"""Compare portable MCU-path rendering with the original RM-4 task and engine.
Without firmware, replay the independent archived PCM hashes. With firmware,
execute the original ROM and compare every PCM byte. The optional compiled
Thumb interpreter accelerates the instruction-level oracle only.
"""
import argparse, csv, gzip, hashlib, json, os, subprocess, sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'research'))
from tone_pcm import run
from tone_oracle import SHA

def one(args):
    row, exe, firmware, fast = args
    path=ROOT/row['repository_path']; data=path.read_bytes()
    assert hashlib.sha256(data).hexdigest()==row['sha256']
    portable=subprocess.check_output([exe,'--mcu',path],timeout=60)
    result={'name':row['name'],'tag':row['tag'],'asset_sha256':row['sha256'],
            'samples':len(portable)//2,'portable_sha256':hashlib.sha256(portable).hexdigest()}
    if firmware:
        pcm,info=run(Path(firmware).read_bytes(),data,fast)
        result.update(original_sha256=hashlib.sha256(pcm).hexdigest(),original_samples=len(pcm)//2,
                      exact=pcm==portable,steps=info['steps'],timestamp=info['timestamp'],
                      events=info['events'],messages=info['messages'])
        if pcm!=portable:
            result['first_difference']=next((i//2 for i,(a,b) in enumerate(zip(pcm,portable)) if a!=b),min(len(pcm),len(portable))//2)
    return result

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--build',default='build');ap.add_argument('--firmware',type=Path);ap.add_argument('--fast',type=Path);ap.add_argument('--jobs',type=int,default=1);ap.add_argument('--capture',type=Path);ap.add_argument('--tone');a=ap.parse_args()
    if a.firmware and hashlib.sha256(a.firmware.read_bytes()).hexdigest()!=SHA:ap.error('incorrect MCU image')
    if a.capture and not a.firmware:ap.error('capture requires original firmware')
    rows=[r for r in csv.DictReader((ROOT/'ringtones/manifest.csv').open()) if r['format']=='nrt-candidates' and (not a.tone or r['name']==a.tone)]
    assert rows
    exe=ROOT/a.build/'toneplay'
    expected={}
    if not a.firmware:
        archive=json.loads(gzip.decompress((ROOT/'tests/reference/tone_pcm.json.gz').read_bytes()))
        assert archive['firmware_sha256']==SHA
        expected={c['name']:c for c in archive['cases']}
    results=[]
    with ProcessPoolExecutor(max_workers=a.jobs) as pool:
        for r in pool.map(one,[(row,exe,a.firmware,a.fast) for row in rows]):
            if not a.firmware:
                orig=expected[r['name']];r['exact']=r['portable_sha256']==orig['original_sha256'] and r['samples']==orig['original_samples'] and r['asset_sha256']==orig['asset_sha256']
            print(f"{r['name']}: {'PASS' if r['exact'] else 'FAIL'} {r['samples']} samples" + (f" first difference {r['first_difference']}" if 'first_difference' in r else ''),flush=True)
            results.append(r)
    if a.capture:
        a.capture.write_bytes(gzip.compress(json.dumps({'firmware_sha256':SHA,'cases':results},indent=2).encode(),mtime=0))
    print(f"{sum(r['exact'] for r in results)}/{len(results)} exact; {sum(r['samples'] for r in results)} portable samples",flush=True)
    return 0 if all(r['exact'] for r in results) else 1
if __name__=='__main__':raise SystemExit(main())
