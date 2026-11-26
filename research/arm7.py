"""Bounded ARMv4T instruction interpreter. Big-endian Nokia memory.
No operating system, peripherals, MMU, exception model or complete ISA.
Unimplemented instructions fail closed; no synthesis arithmetic hooks.
"""
from pathlib import Path
ROOT=Path(__file__).resolve().parent
MASK=0xffffffff
ROM=[]  # The standalone oracle always supplies its own decoded image.
def s32(v):
    v &= MASK
    return v-(1<<32) if v>>31 else v
class CPU:
    def __init__(self,rom=None):
        self.rom=rom if rom is not None else ROM; self.thumb=True; self.arm_steps=0; self.thumb_steps=0; self.r=[0]*16; self.mem=bytearray(0x20000); self.r[13]=0x1f000; self.r[14]=0x20001
        self.n=self.z=self.c=self.v=False
        self.hooks={}
        self.observers={}
    def load(self,a,n,signed=False):
        if 0<=a and a+n<=len(self.mem): b=self.mem[a:a+n]
        else:
            for start,blob in self.rom:
                if start<=a and a+n<=start+len(blob):b=blob[a-start:a-start+n];break
            else: raise RuntimeError(f'invalid read {a:08x}/{n}')
        return int.from_bytes(b,'big',signed=signed)&MASK
    def put(self,a,n,v):
        assert 0<=a and a+n<=len(self.mem),(hex(a),n)
        self.mem[a:a+n]=(v&((1<<(8*n))-1)).to_bytes(n,'big')
    def nz(self,v):
        v&=MASK;self.n=bool(v>>31); self.z=v==0;return v
    def add(self,a,b):
        q=a+b;v=self.nz(q); self.c=q>MASK;self.v=bool((~(a^b)&(a^v))>>31&1);return v
    def sub(self,a,b):
        v=self.nz(a-b);self.c=a>=b;self.v=bool(((a^b)&(a^v))>>31&1);return v
    def shift(self,x,k,t):
        if k==0:return self.nz(x)
        if t==0: v=x<<k;self.c=bool(x>>(32-k)&1) if k<=32 else False
        elif t==1: v=x>>k;self.c=bool(x>>(k-1)&1) if k<=32 else False
        else: v=s32(x)>>k;self.c=bool((s32(x)>>(k-1))&1)
        return self.nz(v)
    def run(self,start,args,limit=50000,stop=None):
        self.r[:len(args)]=args;self.r[15]=start
        for _ in range(limit):
            r=self.r;pc=r[15]
            if pc==stop or pc==0x20000:return
            if pc in self.observers:self.observers[pc](self)
            if pc in self.hooks:
                self.hooks[pc](self);self.branch_exchange(r[14]);continue
            if not self.thumb:
                self.arm_step(pc);self.arm_steps+=1;continue
            self.thumb_steps+=1
            op=self.load(pc,2);r[15]=pc+2
            if op&0xf800==0x1800:
                a=(op>>3)&7;b=(op>>6)&7;d=op&7;x=b if op&0x400 else r[b]
                r[d]=(self.sub if op&0x200 else self.add)(r[a],x)
            elif op&0xe000==0:
                t=(op>>11)&3;k=(op>>6)&31;a=(op>>3)&7;d=op&7
                r[d]=self.shift(r[a],k if k or t==0 else 32,t)
            elif op&0xe000==0x2000:
                t=(op>>11)&3;d=(op>>8)&7;x=op&255
                if t==0:r[d]=self.nz(x)
                elif t==1:self.sub(r[d],x)
                elif t==2:r[d]=self.add(r[d],x)
                else:r[d]=self.sub(r[d],x)
            elif op&0xfc00==0x4000:
                t=(op>>6)&15;s=(op>>3)&7;d=op&7;x,y=r[d],r[s]
                if t==0:r[d]=self.nz(x&y)
                elif t==1:r[d]=self.nz(x^y)
                elif t in (2,3,4):r[d]=self.shift(x,y&255,t-2)
                elif t==5:
                    carry=int(self.c);r[d]=self.adc(x,y,carry)
                elif t==6:
                    carry=int(self.c);r[d]=self.adc(x,(~y)&MASK,carry)
                elif t==7:
                    k=y&255
                    if k:
                        k%=32;r[d]=self.nz((x>>k)|(x<<(32-k)));self.c=bool(r[d]>>31)
                    else:r[d]=self.nz(x)
                elif t==8:self.nz(x&y)
                elif t==9:r[d]=self.sub(0,y)
                elif t==10:self.sub(x,y)
                elif t==11:self.add(x,y)
                elif t==12:r[d]=self.nz(x|y)
                elif t==13:r[d]=self.nz(x*y)
                elif t==14:r[d]=self.nz(x&~y)
                elif t==15:r[d]=self.nz(~y)
                else:raise RuntimeError(f'alu {op:04x}')
            elif op&0xfc00==0x4400:
                t=(op>>8)&3;d=(op&7)|((op>>4)&8);s=(op>>3)&15
                x=pc+4 if s==15 else r[s]
                y=pc+4 if d==15 else r[d]
                if t==0:
                    r[d]=(y+x)&MASK
                    if d==15:r[d]&=~1
                elif t==1:self.sub(y,x)
                elif t==2:
                    r[d]=x
                    if d==15:r[d]&=~1
                elif t==3:
                    self.branch_exchange(x)
            elif op&0xf800==0x4800:r[(op>>8)&7]=self.load(((pc+4)&~3)+4*(op&255),4)
            elif op&0xf000==0x5000:
                t=(op>>9)&7;a=(r[(op>>3)&7]+r[(op>>6)&7])&MASK;d=op&7
                n=[4,2,1,1,4,2,1,2][t]
                if t<3:self.put(a,n,r[d])
                else:r[d]=self.load(a,n,t in (3,7))
            elif op&0xe000==0x6000 or op&0xf000==0x8000:
                n=2 if op&0xf000==0x8000 else (1 if op&0x1000 else 4)
                a=r[(op>>3)&7]+n*((op>>6)&31);d=op&7
                if op&0x800:r[d]=self.load(a,n)
                else:self.put(a,n,r[d])
            elif op&0xf000==0x9000:
                a=r[13]+4*(op&255);d=(op>>8)&7
                if op&0x800:r[d]=self.load(a,4)
                else:self.put(a,4,r[d])
            elif op&0xf000==0xa000:
                base=r[13] if op&0x800 else ((pc+4)&~3)
                r[(op>>8)&7]=(base+4*(op&255))&MASK
            elif op&0xff00==0xb000:
                r[13]=(r[13]+(-1 if op&0x80 else 1)*4*(op&127))&MASK
            elif op&0xfe00 in (0xb400,0xbc00):
                pop=bool(op&0x800);regs=[i for i in range(8) if op&(1<<i)]
                if op&0x100:regs.append(15 if pop else 14)
                if pop:
                    for i in regs:r[i]=self.load(r[13],4);r[13]+=4
                    if 15 in regs:
                        if r[15]==0x20001:return
                        r[15]&=~1
                else:
                    r[13]-=4*len(regs)
                    for j,i in enumerate(regs):self.put(r[13]+4*j,4,r[i])
            elif op&0xf000==0xc000:
                a=(op>>8)&7;p=r[a];load=op&0x800
                for d in range(8):
                    if op&(1<<d):
                        if load:r[d]=self.load(p,4)
                        else:self.put(p,4,r[d])
                        p+=4
                if not load or not (op&(1<<a)):r[a]=p
            elif op&0xf000==0xd000:
                cond=(op>>8)&15
                take=[self.z,not self.z,self.c,not self.c,self.n,not self.n,self.v,not self.v,self.c and not self.z,not self.c or self.z,self.n==self.v,self.n!=self.v,not self.z and self.n==self.v,self.z or self.n!=self.v][cond]
                if take:r[15]=pc+4+2*((op&255)-(256 if op&128 else 0))
            elif op&0xf800==0xf000:
                lo=self.load(pc+2,2);assert lo&0xf800==0xf800
                off=((op&2047)<<12)|((lo&2047)<<1)
                if off&0x400000:off-=0x800000
                dest=pc+4+off;r[14]=(pc+4)|1
                r[15]=dest
            elif op&0xf800==0xe000:r[15]=pc+4+2*((op&2047)-(2048 if op&1024 else 0))
            else:raise RuntimeError(f'unsupported Thumb opcode {op:04x} at {pc:08x}')
        raise RuntimeError('instruction budget exceeded')

    def branch_exchange(self,value):
        self.thumb=bool(value&1)
        self.r[15]=value&(~1 if self.thumb else ~3)
    def condition(self,cond):
        return [self.z,not self.z,self.c,not self.c,self.n,not self.n,self.v,not self.v,self.c and not self.z,not self.c or self.z,self.n==self.v,self.n!=self.v,not self.z and self.n==self.v,self.z or self.n!=self.v,True,False][cond]
    def adc(self,a,b,c):
        q=a+b+c;v=self.nz(q);self.c=q>MASK
        self.v=not -(1<<31)<=s32(a)+s32(b)+c<(1<<31)
        return v
    def shifter(self,x,kind,k,register=False):
        if k==0:
            if register or kind==0:return x,self.c
            if kind==3:return ((int(self.c)<<31)|(x>>1)),bool(x&1)
            k=32
        if kind==0:return (x<<k)&MASK,bool(x>>(32-k)&1) if k<=32 else False
        if kind==1:return x>>k,bool(x>>(k-1)&1) if k<=32 else False
        if kind==2:return (s32(x)>>min(k,32))&MASK,bool((s32(x)>>(min(k,32)-1))&1)
        k%=32;v=((x>>k)|(x<<(32-k)))&MASK
        return v,bool(v>>31)
    def arm_step(self,pc):
        r=self.r;op=self.load(pc,4);r[15]=pc+4
        if not self.condition(op>>28):return
        def reg(i):return (pc+8)&MASK if i==15 else r[i]
        if op&0x0ffffff0==0x012fff10:
            self.branch_exchange(reg(op&15));return
        if op&0x0e000000==0x0a000000:
            off=op&0xffffff
            if off&0x800000:off-=0x1000000
            if op&0x01000000:r[14]=pc+4
            r[15]=(pc+8+off*4)&MASK;return
        if op&0x0e000000==0x08000000:
            if op&0x00400000:raise RuntimeError('ARM user-bank transfer unsupported')
            rn=(op>>16)&15;regs=[i for i in range(16) if op&(1<<i)]
            if not regs:raise RuntimeError('ARM empty register list')
            base=reg(rn);delta=4*len(regs);up=bool(op&0x00800000);pre=bool(op&0x01000000)
            addr=base+(4 if pre else 0) if up else base-delta+(0 if pre else 4)
            for i in regs:
                if op&0x00100000:r[i]=self.load(addr&MASK,4)
                else:self.put(addr&MASK,4,reg(i) if i!=15 else pc+12)
                addr+=4
            if op&0x00200000:r[rn]=(base+(delta if up else -delta))&MASK
            if op&0x00100000 and 15 in regs:r[15]&=~3
            return
        if op&0x0c000000==0x04000000:
            rn=(op>>16)&15;rd=(op>>12)&15;base=reg(rn)
            if op&0x02000000:
                if op&16:raise RuntimeError('ARM invalid register offset')
                off,_=self.shifter(reg(op&15),(op>>5)&3,(op>>7)&31)
            else:off=op&4095
            updated=(base+(off if op&0x00800000 else -off))&MASK
            addr=updated if op&0x01000000 else base
            width=1 if op&0x00400000 else 4
            if op&0x00100000:r[rd]=self.load(addr,width)
            else:self.put(addr,width,reg(rd) if rd!=15 else pc+12)
            if not op&0x01000000 or op&0x00200000:r[rn]=updated
            if op&0x00100000 and rd==15:r[15]&=~3
            return
        if op&0x0fc000f0==0x00000090:
            rd=(op>>16)&15;v=reg(op&15)*reg((op>>8)&15)
            if op&0x00200000:v+=reg((op>>12)&15)
            r[rd]=v&MASK
            if op&0x00100000:self.nz(v)
            return
        if op&0x0e000090==0x90 and ((op>>5)&3):
            rn=(op>>16)&15;rd=(op>>12)&15;kind=(op>>5)&3
            off=((op>>4)&0xf0)|(op&15) if op&(1<<22) else reg(op&15)
            base=reg(rn);updated=(base+(off if op&(1<<23) else -off))&MASK
            addr=updated if op&(1<<24) else base;n=1 if kind==2 else 2
            if op&(1<<20):
                x=self.load(addr,n);r[rd]=(x-(1<<(n*8)) if kind>=2 and x&(1<<(n*8-1)) else x)&MASK
            elif kind==1:self.put(addr,n,reg(rd))
            else:raise RuntimeError('invalid ARM signed store')
            if not op&(1<<24) or op&(1<<21):r[rn]=updated
            return
        if op&0x0c000000==0 and (op&0x02000000 or op&0x90!=0x90):
            typ=(op>>21)&15;rd=(op>>12)&15;a=reg((op>>16)&15);oldc,oldv,oldn,oldz=self.c,self.v,self.n,self.z
            if op&0x02000000:
                k=((op>>8)&15)*2;b=op&255;b=((b>>k)|(b<<(32-k)))&MASK
                carry=bool(b>>31) if k else oldc
            else:
                k=(reg((op>>8)&15)&255) if op&16 else (op>>7)&31
                b,carry=self.shifter(reg(op&15),(op>>5)&3,k,bool(op&16))
            if typ in (0,8):v=a&b
            elif typ in (1,9):v=a^b
            elif typ in (2,10):v=self.sub(a,b)
            elif typ==3:v=self.sub(b,a)
            elif typ in (4,11):v=self.add(a,b)
            elif typ==5:v=self.adc(a,b,int(oldc))
            elif typ==6:v=self.adc(a,(~b)&MASK,int(oldc))
            elif typ==7:v=self.adc(b,(~a)&MASK,int(oldc))
            elif typ==12:v=a|b
            elif typ==13:v=b
            elif typ==14:v=a&~b
            else:v=~b
            v&=MASK
            if op&0x00100000 or 8<=typ<=11:
                if typ in (0,1,8,9,12,13,14,15):self.nz(v);self.c=carry
            else:self.c,self.v,self.n,self.z=oldc,oldv,oldn,oldz
            if not 8<=typ<=11:
                r[rd]=v
                if rd==15:r[15]&=~3
            return
        raise RuntimeError(f'unsupported ARM opcode {op:08x} at {pc:08x}')

