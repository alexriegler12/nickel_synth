'''DCT4 flash descrambler, vectorized implementation of public g3gg0 DCT4Crypt transform.
Constants checked against sp00nznet/nokia-recomp recompiler/dct4decrypt.py.
Only user-supplied firmware files processed.'''
from pathlib import Path
import numpy as np, hashlib, json, re, argparse
MBIT=[0x1221,0xa91a,0x52a5,0x0908,0xa918,0x1020,0xffff,0x52a1,0x0100,0x1220,0xad1a,0x0900,0x1000,0x2908,0x5221,0xa908]
MADDR=[0x0fae,0x3e7f,0xc99f,0xd6f7,0xa71b,0x14c4,0x52a5,0xcbb1,0x4285,0xefdf,0xdff7,0x5080,0xee9f,0,0x8432,0x5221,0x4084,0xa91a,0x56e7,0xb93a,0x5b21,0xa818,0,0xefdf]
ADJ=[(0x00140,0x1000),(0x00220,0x52a1),(0x00480,0x1221),(0x00600,0xb928),(0x00810,0x5221),(0x00840,0x1220),(0x00900,0x2008),(0x01020,0x1221),(0x01080,0x0908),(0x01100,0x52a1),(0x02020,0x0100),(0x02080,0xfbbd),(0x04010,0xa91a),(0x04040,0xa908),(0x08008,0x2908),(0x09000,0x1000),(0x0a000,0xbd3a),(0x10010,0xad1a),(0x10040,0x5221),(0x10400,0x0908),(0x20200,0x53a5),(0x40040,0xa91a),(0x44000,0x1b20),(0x80100,0xa918),(0x800000,0xb908)]
x=np.arange(65536,dtype=np.uint16);y=np.zeros_like(x)
for i,v in enumerate(MBIT):y^=np.where(x&(1<<i),v,0).astype(np.uint16)
assert len(np.unique(y))==65536
DE=np.zeros_like(x);DE[y]=x

def read_flash(b):
 p=5+int.from_bytes(b[1:5],'big');chunks=[]
 while p<len(b):
  t=b[p];p+=1
  if t==0x25:p+=1+b[p];continue
  if t==0x21:p+=5;continue
  if t==0x20:p+=5+int.from_bytes(b[p:p+4],'big');continue
  if t!=0x14:raise ValueError((hex(p-1),hex(t)))
  a=int.from_bytes(b[p:p+4],'big');n=int.from_bytes(b[p+5:p+8],'big');p+=9
  assert p+n<=len(b) and n%2==0
  chunks.append((a,b[p:p+n]));p+=n
 start=min(a for a,b in chunks);end=max(a+len(b) for a,b in chunks);out=bytearray(end-start)
 for a,b in chunks:out[a-start:a-start+len(b)]=b
 return bytes(out),start,len(chunks)
def decode(raw,base,key=None):
 w=np.frombuffer(raw,dtype='>u2').astype(np.uint16);a=np.arange(len(w),dtype=np.uint32)*2+base
 for i,v in enumerate(MADDR):w^=np.where(a&(1<<(i+1)),v,0).astype(np.uint16)
 for mask,v in ADJ:w^=np.where((a&mask)==mask,v,0).astype(np.uint16)
 w=DE[w];
 if key is None:key=int(w[0x84//2])^65535
 w^=key
 result=w.astype('>u2').tobytes()
 if base==0x1000000:result=raw[:0x84]+result[0x84:]
 return result,key

def main():
    parser=argparse.ArgumentParser(description="Decode the user-supplied RM-4 v8.11 MCU and PPM flash files; NumPy required.")
    parser.add_argument("--mcu",type=Path,required=True)
    parser.add_argument("--ppm",type=Path,required=True)
    parser.add_argument("--output",type=Path,required=True)
    args=parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    key=None
    for path,role,expected in ((args.mcu,"MCU","088476777bd8ca582ab5d92b252cf18fae6557bd7001dfe533f983ac0432d15d"),
                               (args.ppm,"PPM","03ecee1fe6ffd21152bfb451b5a468063ee869032f54974ac24c458430b807fa")):
        raw,base,count=read_flash(path.read_bytes())
        data,key=decode(raw,base,key)
        actual=hashlib.sha256(data).hexdigest()
        if actual!=expected:raise ValueError(f"{role} decoded SHA-256 mismatch: {actual}")
        (args.output/(role.lower()+".bin")).write_bytes(data)
        print(role,hex(base),len(data),actual)
if __name__=="__main__":main()
