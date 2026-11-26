"""Optional compiled Thumb fast path; ARM and hooks use arm7.py."""
import ctypes as C
from arm7 import CPU
class FastCPU(CPU):
    def __init__(self, rom, library):
        super().__init__(rom)
        assert len(rom)==1
        self.base,self.blob=rom[0]
        self.lib=C.CDLL(str(library)); self.fast=self.lib.fastthumb
        u=C.c_uint32; p=C.POINTER(u); b=C.c_void_p
        self.fast.argtypes=[p,p,b,u,b,u,u,b,u,u];self.fast.restype=u
        self._rom=C.create_string_buffer(self.blob)
    def run(self,start,args,limit=50000,stop=None):
        self.r[:len(args)]=args;self.r[15]=start
        guard=bytearray((len(self.blob)+1)//2)
        for a in set(self.hooks)|set(self.observers):
            if self.base<=a<self.base+len(self.blob):guard[(a-self.base)//2]=1
        gm=(C.c_ubyte*len(guard)).from_buffer(guard)
        ram=(C.c_ubyte*len(self.mem)).from_buffer(self.mem)
        while limit>0:
            pc=self.r[15]
            if pc==stop or pc in (0x20000,0x20001):return
            if pc in self.observers or pc in self.hooks:
                if pc in self.observers:self.observers[pc](self)
                if pc in self.hooks:
                    self.hooks[pc](self);self.branch_exchange(self.r[14]);limit-=1;continue
                obs=self.observers.pop(pc)
                try:self._one(pc)
                finally:self.observers[pc]=obs
                limit-=1;continue
            if not self.thumb:
                self.arm_step(pc);self.arm_steps+=1;limit-=1;continue
            regs=(C.c_uint32*16)(*self.r)
            flags=(C.c_uint32*6)(self.n,self.z,self.c,self.v,self.thumb,0)
            count=self.fast(regs,flags,ram,len(self.mem),self._rom,len(self.blob),self.base,gm,stop if stop is not None else 0xffffffff,limit)
            self.r[:]=regs;self.n,self.z,self.c,self.v,self.thumb=map(bool,flags[:5])
            if flags[5]:raise RuntimeError('accelerated memory access outside mapped image')
            self.thumb_steps+=count;limit-=count
            if not count:self._one(pc);limit-=1
        if self.r[15] not in (0x20000,0x20001,stop):raise RuntimeError('instruction budget exceeded')
    def _one(self,pc):
        try:super().run(pc,[],limit=1)
        except RuntimeError as e:
            if str(e)!='instruction budget exceeded':raise
