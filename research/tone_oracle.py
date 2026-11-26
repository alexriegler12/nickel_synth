#!/usr/bin/env python3
"""Execute RM-4 ringtone service, logging note requests and OS timer calls.
Not a handset/DSP PCM oracle: audio and physical control outputs are boundaries.
"""
import argparse, hashlib, json
from pathlib import Path
from arm7 import CPU
SHA='088476777bd8ca582ab5d92b252cf18fae6557bd7001dfe533f983ac0432d15d'
BASE=0x1000000; G=0x7184; DATA=0x180000; DESC=0x17f000

def trace(rom, payload, slot=2, volume=5, passes=1, mode=0xf1, route_index=0, scale=10, arm_calls=None, extension=None):
    c=CPU([(BASE,rom)]); c.mem=bytearray(0x200000)
    s=G+0x30+slot*28; c.mem[DATA:DATA+len(payload)]=payload
    c.put(DESC,4,DATA); c.put(DESC+4,1,slot)
    c.put(s+12,1,volume); c.put(s+14,1,1); c.put(s+26,1,scale)
    c.put(s+27,1,passes); c.put(G+4,1,slot)
    # Independent route selection; model a no-accessory environment.
    c.put(0xfeba,2,route_index); c.put(0x4510,1,0)
    events=[]; routes=[]; controls=[]; timers=[]; schedule=[]; gain=[]
    now=0; pending=None
    # Optional synthetic-command probes. Existing archived factory traces are
    # unchanged. Record the portable interface at actual firmware branches.
    extra=[]
    resume=list(extension.get('resume', [])) if extension is not None else []
    def record(kind,op,value=0,key=0,duration=0,actual_gain=None):
        if extension is not None:
            extra.append([kind,op,value,c.load(s+13,1) if actual_gain is None else actual_gain,
                          key,c.load(G+12,4),duration,c.load(s+18,1),c.load(s+16,1)])
    def current():return c.load(c.load(s+4,4),1)
    def operand():return c.load(c.load(s+4,4)+1,1)

    def call(addr,*args):
        c.thumb=True;c.r[13]=0x1f000;c.r[14]=0x20001
        try:c.run(addr,list(args),limit=3000000)
        except Exception as e:raise RuntimeError(f'{e}; pc={c.r[15]:08x}, regs={[hex(x) for x in c.r]}') from e
        return c.r[0]
    def obs_note(cpu):
        p=cpu.load(s+4,4); op=cpu.load(p,1); d=cpu.load(p+1,1)
        events.append([cpu.load(G+12,4),op,cpu.r[6],d,cpu.load(s+13,1)])
        schedule.append([cpu.load(G+12,4),op,cpu.r[6],d])
        record(2 if cpu.r[6] else 3,op,d,cpu.r[6],d*5)
    def raw_control(cpu):
        schedule.append([cpu.load(G+12,4),10,cpu.load(cpu.r[0]+1,1),0])
        record(1,10,operand())
    def raw_ramp(cpu):
        schedule.append([cpu.load(G+12,4),9,0,0])
    def obs_control(cpu):
        controls.append([cpu.load(G+12,4),cpu.r[0]])
    def arm_route(cpu):
        routes.append([cpu.r[3],cpu.r[0],'arm',cpu.load(s+13,1)])
        if arm_calls is not None:
            arm_calls.append((cpu.r[3],cpu.r[0],bool(cpu.r[1]),cpu.r[2],cpu.load(s+13,1)))
        cpu.put(0x4510,1,2)
    def dsp_route(cpu):routes.append([cpu.load(G+12,4),cpu.r[0],'dsp',cpu.r[1]])
    def timer(cpu):
        nonlocal pending
        timers.append([cpu.r[0],cpu.r[1]])
        if cpu.r[0]==0x14:pending=now+5*cpu.r[1]
        cpu.r[0]=1
    def no(cpu):cpu.r[0]=0
    c.observers[0x108204c]=obs_note; c.observers[0x1081c14]=obs_control
    c.observers[0x1081f76]=raw_control; c.observers[0x1081f1e]=raw_ramp
    c.hooks.update({0x1076d4a:arm_route,0x10fc58a:dsp_route,0x10e65c6:timer,
                    0x10e66e2:no,0x10e67d2:no,0x106821a:no,0x10681b6:no,
                    0x10c7f48:no,0x10c7f56:no,0x10c7c98:no,0x10c7bb4:no,
                    0x10c7bb0:no,0x1068096:no,0x1076d74:no,0x10fc522:no,
                    0x10e74be:no})
    if extension is not None:
        def config(cpu):
            if current()==1:record(1,1,cpu.load(s+15,1))
        def step(cpu):record(1,8,operand())
        def ramp_done(cpu):
            if current()==9:record(1,9)
        def mode_pop(cpu):
            if cpu.r[0]:record(1,14,cpu.load(s+18,1))
        def flag(cpu):record(1,cpu.load(cpu.load(s+4,4)-1,1),cpu.load(G+1,1))
        def dsp_special(cpu):
            record(5,4,cpu.r[0],duration=cpu.load(cpu.load(s+4,4)+2,1)*5,actual_gain=cpu.r[1])
            cpu.r[0]=0
        def wait(cpu):record(4,13)
        c.observers.update({0x1081ece:config,0x1081f74:step,0x1081fd4:ramp_done,
                            0x1081f06:mode_pop,0x1082020:flag,0x1082008:wait})
        c.hooks[0x10fc6c2]=dsp_special
    call(0x108212e,slot,DESC,mode,0)
    # Explicit bounded pass selection (original setter at 0108273c).
    call(0x108273c,slot,passes)
    def push_mode(value):
        c.put(DESC+16,1,value)
        assert call(0x1081e14,1,DESC+16)==1
    if extension is not None:
        for value in extension.get('fifo',[]):push_mode(value)
    for i in range(10000):
        # Every invocation corresponds to a timer dispatch, not wall-clock CPU time.
        next_time=c.load(G+12,4)
        # Virtual timer ordering: ramp before a note at the same timestamp.
        # Execute the real task handler, stopping at its next mailbox receive.
        while pending is not None and pending<=next_time:
            now=pending; pending=None
            c.thumb=True; c.r[5]=G; c.r[6]=0; c.r[13]=0x1f000
            c.run(0x1082484,[],limit=10000,stop=0x10821ac)
            gain.append([now,c.load(s+13,1)])
        now=next_time
        r=call(0x1081e70,slot)
        if r==255:break
        if r!=slot:raise RuntimeError(f'unexpected slot {r}')
        if extension is not None and current()==13 and c.load(s+25,1)==3 and not c.load(G+3,1):
            if not resume:break
            push_mode(resume.pop(0))
    else:raise RuntimeError('timer dispatch limit')
    result=dict(schedule=schedule,gain=gain,events=events,routes=routes,controls=controls,timers=timers,timestamp=c.load(G+12,4),steps=c.arm_steps+c.thumb_steps)
    if extension is not None:result['extended']=extra
    return result

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--firmware',type=Path,required=True);p.add_argument('tones',type=Path,nargs='+');p.add_argument('--out',type=Path);p.add_argument('--slot',type=int,default=2);p.add_argument('--volume',type=int,default=5);p.add_argument('--passes',type=int,default=1);p.add_argument('--route',type=int,default=0);p.add_argument('--scale',type=int,default=10);a=p.parse_args()
    rom=a.firmware.read_bytes()
    if hashlib.sha256(rom).hexdigest()!=SHA:p.error("incorrect decoded MCU image")
    results={}
    for f in a.tones:
        result=trace(rom,f.read_bytes(),a.slot,a.volume,a.passes,route_index=a.route,scale=a.scale);results[f.name]=result
        print(f.name,len(result['events']),result['timestamp'],len(result['routes']),result['steps'],flush=True)
    if a.out:a.out.write_text(json.dumps(results,indent=2)+'\n')
if __name__=='__main__':main()
