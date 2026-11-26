#!/usr/bin/env python3
"""Compose original tone interpreter, mailbox wrapper, task and PCM renderer.
OS clock follows nominal interpreter schedule; external gain and DMA modeled.
"""
from arm7 import CPU
from tone_oracle import trace, SHA
import hashlib, argparse, pathlib, json
from fastcpu import FastCPU

def run(rom,payload,fast=None):
    calls=[]; result=trace(rom,payload,arm_calls=calls)
    c=FastCPU([(0x1000000,rom)],fast) if fast else CPU([(0x1000000,rom)])
    c.mem=bytearray(0x200000); heap=0x30000; desc=0x17f000; out=0x22000
    c.put(desc+4,1,2)
    def alloc(cpu):
        nonlocal heap
        n=cpu.r[0]; a=heap;heap+=(n+7)&~7
        assert heap<desc;cpu.r[0]=a;cpu.mem[a:a+n]=bytes(n)
    def no(cpu):cpu.r[0]=0
    c.hooks.update({0x10e7186:alloc,0x10e6d5a:alloc,0x10e74be:no,0x10e4fb4:no,0x10fc880:no,0x10fc99c:no,0x10e65c6:no,0x10e66e2:no})
    def call(addr,*args):
        c.thumb=True;c.r[13]=0x1e000;c.r[14]=0x20001
        c.run(addr,list(args),limit=3000000)
    pos=0; pcm=bytearray(); scheduled=[];messages=[]
    def advance(t):
        nonlocal pos
        e=c.load(0x4518,4)
        while pos<t:
            n=min(t-pos,50)
            if e:
                call(0x107638c,e,n,out)
                data=c.mem[out:out+n*80]
                le=bytearray(len(data));le[::2]=data[1::2];le[1::2]=data[::2];pcm.extend(le)
            else:pcm.extend(bytes(n*80))
            pos+=n
    def observe_on(cpu):scheduled.append([cpu.r[2],cpu.r[1],1])
    def observe_off(cpu):scheduled.append([cpu.r[1],0,0])
    c.observers.update({0x10764aa:observe_on,0x1076560:observe_off})
    for t,key,has_desc,mode,gain in calls:
        advance(t);c.put(0x71b4+2*28+13,1,gain)
        c.hooks[0x10e50f4]=lambda cpu:cpu.r.__setitem__(0,t)
        sent=[];c.hooks[0x10e5f74]=lambda cpu:sent.append(cpu.r[1])
        call(0x1076d4a,key,desc if has_desc else 0,mode)
        assert len(sent)==1
        m=sent[0];messages.append(c.mem[m:m+16].hex())
        # Enter after mailbox receive with original prologue stack and r7.
        c.thumb=True;c.r[13]=0x1f000-0x54-20;c.r[14]=0x20001;c.r[7]=0x71b4
        c.run(0x1076954,[m],limit=1000000,stop=0x1076950)
    advance(result['timestamp']+175)
    return bytes(pcm),dict(events=scheduled,messages=messages,steps=c.arm_steps+c.thumb_steps,timestamp=result['timestamp'])

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--firmware',type=pathlib.Path,required=True);p.add_argument('--fast',type=pathlib.Path);p.add_argument('--output',type=pathlib.Path,required=True);p.add_argument('tone',type=pathlib.Path);a=p.parse_args();rom=a.firmware.read_bytes();assert hashlib.sha256(rom).hexdigest()==SHA
    pcm, info=run(rom,a.tone.read_bytes(),a.fast);a.output.write_bytes(pcm);print(json.dumps(info))
if __name__=='__main__':main()
