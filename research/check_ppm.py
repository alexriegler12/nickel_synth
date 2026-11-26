#!/usr/bin/env python3
"""Verify every extracted tone against a locally supplied decoded RM-4 PPM."""
import csv
import hashlib
from pathlib import Path
import sys
from extract_named_tones import records
root = Path(__file__).resolve().parents[1]
rows = list(csv.DictReader((root/'ringtones/manifest.csv').open()))
ppm = Path(sys.argv[1]).read_bytes()
assert hashlib.sha256(ppm).hexdigest() == rows[0]['image_sha256'], 'different PPM'
found = {(tag,name):payload for _,_,_,tag,name,_,_,payload,_,_ in records(ppm)}
assert len(found) == len(rows)
for row in rows:
    payload = found[row['tag'],row['name']]
    assert payload == (root/row['repository_path']).read_bytes()
print(f'{len(rows)} exact PPM payloads')
