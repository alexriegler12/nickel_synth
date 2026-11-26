#!/usr/bin/env python3
"""Generate typed ROM constants from the exact RM-4 v8.11 decoded MCU."""
from pathlib import Path
import struct,hashlib,sys
root=Path(__file__).resolve().parent.parent
path=Path(sys.argv[1]);b=path.read_bytes();assert hashlib.sha256(b).hexdigest()=='088476777bd8ca582ab5d92b252cf18fae6557bd7001dfe533f983ac0432d15d'
def at(a,n):return b[a-0x1000000:a-0x1000000+n]
def arr(name,typ,vals):
 print('static const %s %s[%d]={'%(typ,name,len(vals)))
 for i in range(0,len(vals),16):print(' '+','.join(str(v) for v in vals[i:i+16])+',')
 print('};')
print('/* Extracted from RM-4 v8.11 0x115dd2c..0x1160830. Do not edit. */')
for i,a in enumerate(range(0x115dd2c,0x115dddc,16),1):
 ptr,fn,period,n,_=struct.unpack('>IIIHH',at(a,16))
 if ptr:
  vals=list(at(ptr,n if fn==0x10768a3 else 2*n))
  arr('romwave%d'%i,'unsigned char',vals)
print('static const RomWave romwaves[]={\n {0,0,0,0},')
for i,a in enumerate(range(0x115dd2c,0x115dddc,16),1):
 ptr,fn,period,n,_=struct.unpack('>IIIHH',at(a,16));mode={0x10767c3:1,0x107680f:2,0x1076847:3,0x10768a3:4}[fn]
 print(' {%s,%d,%d,%d},'%('romwave%d'%i if ptr else '0',period,n,mode))
print('};\nstatic const RomInstrument romins[14]={')
for i in range(14):
 x=at(0x116059c+i*36,36);p,q=struct.unpack('>II',x[:8]);w=lambda v:0 if not v else (v-0x115dd2c)//16+1
 e=[struct.unpack('>hhIhH',x[j:j+12]) for j in (8,20)]
 key,transpose,detune=struct.unpack('>Bbh',x[32:]);print(' {{%d,%d},{{%d,%d,%d,%d},{%d,%d,%d,%d}},%d,%d,%d},'%(w(p),w(q),*e[0][:4],*e[1][:4],key,transpose,detune))
print('};');arr('rommap','unsigned char',list(at(0x1160794,128)));arr('romdrum','unsigned char',list(at(0x1160814,47)))
