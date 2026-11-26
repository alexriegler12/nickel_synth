#!/usr/bin/env python3
"""Verify names, addresses, record metadata and payloads against a decoded PPM."""
import argparse
import csv
import hashlib
from pathlib import Path
from extract_named_tones import records
ROOT=Path(__file__).resolve().parents[1]
BASE=0x1170000

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('ppm',type=Path);p.add_argument('--catalog',type=Path)
    a=p.parse_args();rows=list(csv.DictReader((ROOT/'ringtones/manifest.csv').open()))
    ppm=a.ppm.read_bytes()
    assert hashlib.sha256(ppm).hexdigest()==rows[0]['image_sha256'],'different PPM'
    found={}
    for pos,body,size,tag,name,flags,header,payload,pad,trailer in records(ppm):
        key=(tag,name);assert key not in found
        found[key]=(pos,body,size,flags,header,payload,pad,trailer)
    assert len(found)==len(rows)
    catalog=[]
    for row in rows:
        pos,body,size,flags,header,payload,pad,trailer=found[row['tag'],row['name']]
        assert BASE+pos==int(row['record_address'],16)
        assert BASE+body==int(row['payload_address'],16)
        assert size==int(row['record_bytes']) and len(payload)==int(row['payload_bytes'])
        assert pad==int(row['padding_bytes']) and flags==row['flags'] and header==row['record_header'] and trailer==row['trailer_word']
        assert hashlib.sha256(payload).hexdigest()==row['sha256']
        assert payload==(ROOT/row['repository_path']).read_bytes()
        if payload.startswith(b'\x00\x02\xfc\x09'):
            catalog.append(dict(name=row['name'],tag=row['tag'],name_address=f'0x{BASE+pos+16:08x}',
                                utf16be_hex=ppm[pos+16:body].hex(),payload_address=row['payload_address'],
                                payload_bytes=len(payload),trailer_word=trailer,sha256=row['sha256']))
    assert len(catalog)==31
    if a.catalog:
        with a.catalog.open('w',encoding='utf-8',newline='') as f:
            w=csv.DictWriter(f,fieldnames=catalog[0].keys(),lineterminator="\n");w.writeheader();w.writerows(catalog)
    print(f'{len(rows)}/{len(rows)} exact PPM records, including original names, tags, addresses, metadata and payloads; {len(catalog)} monophonic names.')
if __name__=='__main__':main()
