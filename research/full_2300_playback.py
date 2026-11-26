#!/usr/bin/env python3
"""Execute the RM-4 v8.11 ROM-instrument engine; only alloc/free modeled."""
import argparse,hashlib
from pathlib import Path
from arm7 import CPU
p=argparse.ArgumentParser();p.add_argument('midi',type=Path);p.add_argument('--firmware',type=Path,required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--voices',type=int,default=6);p.add_argument('--groups',type=int,default=10000);p.add_argument('--nrt',action='store_true');p.add_argument('--rom-instrument',type=int,default=0);p.add_argument('--part-volume',type=int,default=0);p.add_argument('--transpose',type=int,default=0);p.add_argument('--trace-parser',action='store_true');a=p.parse_args()
mcu=a.firmware.read_bytes();assert hashlib.sha256(mcu).hexdigest()=='088476777bd8ca582ab5d92b252cf18fae6557bd7001dfe533f983ac0432d15d';assert 1<=a.voices<=20
c=CPU([(0x1000000,mcu),(0x1500000,a.midi.read_bytes()+bytes(64))]);c.mem=bytearray(0x200000);heap=0x30000
def alloc(cpu):
 global heap
 n=cpu.r[0];assert n<0x100000;addr=heap;heap+=(n+7)&~7;assert heap<len(cpu.mem);cpu.r[0]=addr;cpu.mem[addr:addr+n]=bytes(n)
c.hooks.update({0x10e6d5a:alloc,0x10e7186:alloc,0x10e74be:lambda cpu:None})
def call(addr,*args):
 c.thumb=True;c.r[13]=0x1f000;c.r[14]=0x20001
 try:c.run(addr,list(args),limit=20000000)
 except Exception:
  print('FAIL',hex(c.r[15]),[hex(x) for x in c.r],flush=True);raise
 return c.r[0]
if a.trace_parser:
 seen={}
 def parser_unknown(cpu):
  ptr=cpu.load(cpu.r[4],4);status=cpu.r[7];key=(ptr,status);seen[key]=seen.get(key,0)+1
  if seen[key] in (1,3):print('unknown',hex(ptr-0x1500000),hex(status),'running',hex(cpu.load(cpu.r[5]+5,1)),'state',cpu.load(cpu.r[5],4),flush=True)
  if seen[key]>=3:raise RuntimeError('original repeated parser state')
 c.observers[0x1075dc8]=parser_unknown
e=0x2000;d=0x2200;out=0x8000;c.put(d+2,1,a.voices)
c.put(d+8,2,a.part_volume);c.put(d+10,1,a.rom_instrument);c.put(d+11,1,a.transpose&255)
call(0x1075eba,e,d,0)
if a.nrt:
 r=call(0x1076464,e);call(0x10764aa,e,46,0);call(0x10764aa,e,49,200);call(0x1076560,e,400)
else:r=call(0x1075fec,e,0x1500000)
print('track',r,'spu',c.load(e+8,2),'units',c.load(e+10,2),flush=True)
spu=c.load(e+8,2);units=c.load(e+10,2);assert spu and units>=2 and spu*units<=2000
with a.output.open('wb') as f:
 for i in range(a.groups):
  if (a.nrt and i==20) or (not a.nrt and call(0x107641e,e)):break
  n=units//2 if i%2==0 else units-units//2;call(0x107638c,e,n,out);data=c.mem[out:out+n*spu*4];f.write(b''.join(bytes((data[j+1],data[j])) for j in range(0,len(data),2)))
  if i%10==0:print('half',i,'tick',c.load(e+4,4),'nonzero bytes',sum(x!=0 for x in data),flush=True)
 else:raise RuntimeError('incomplete')
print('output',a.output.stat().st_size,'sha256',hashlib.sha256(a.output.read_bytes()).hexdigest(),'ARM',c.arm_steps,'Thumb',c.thumb_steps,flush=True)
