/* Optional acceleration of the existing verification emulator. No synthesis
 * routines are lifted or replaced. Unsupported instructions fall back to arm7.py.
 * Host-only research tool, not part of the C89 runtime library. */
#include <stdint.h>
#include <stddef.h>
#include <limits.h>
typedef uint32_t U;
typedef uint64_t W;
#define BIT(x,n) (((x)>>(n))&1u)
#define NZ(x) (n=BIT((x),31),z=((x)==0),(x))
#define ADD(a,b) (w=(W)(a)+(b),v=BIT(~((a)^(b))&((a)^(U)w),31),c=(w>>32)!=0,NZ((U)w))
#define SUB(a,b) (w=(U)((a)-(b)),v=BIT(((a)^(b))&((a)^(U)w),31),c=(a)>=(b),NZ((U)w))
static U rd(const unsigned char *m,U a,unsigned k){U v=0;while(k--)v=(v<<8)|m[a++];return v;}
static void wr(unsigned char *m,U a,unsigned k,U v){while(k){m[a+--k]=(unsigned char)v;v>>=8;}}
#define READ(a,k) ((a)<ms && (k)<=ms-(a)?rd(mem,a,k):((a)>=base && (a)-base<rs && (k)<=rs-((a)-base)?rd(rom,(a)-base,k):(bad=1,0)))
#define WRITE(a,k,x) do{if((a)>=ms||(k)>ms-(a))bad=1;else wr(mem,a,k,x);}while(0)
/* Return number executed; leave PC on the first unsupported or observed instruction. */
unsigned fastthumb(U *r,U *flags,unsigned char *mem,U ms,const unsigned char *rom,U rs,U base,const unsigned char *guard,U stop,U limit){
 U n=flags[0],z=flags[1],c=flags[2],v=flags[3],thumb=flags[4],pc,op,a,b,d,x,y,t,k,p,q,oldc;W w;unsigned count=0,i,j,bad=0;
 while(count<limit&&thumb){
 pc=r[15];if(pc==stop||pc==0x20000||pc<base||pc-base+1>=rs||guard[(pc-base)/2])break;
 op=rd(rom,pc-base,2);r[15]=pc+2;
 if((op&0xf800)==0x1800){a=r[(op>>3)&7];b=(op&0x400)?(op>>6)&7:r[(op>>6)&7];d=op&7;r[d]=(op&0x200)?SUB(a,b):ADD(a,b);}
 else if((op&0xe000)==0){t=(op>>11)&3;k=(op>>6)&31;x=r[(op>>3)&7];d=op&7;if(!k&&t)k=32;goto shift;}
 else if((op&0xe000)==0x2000){t=(op>>11)&3;d=(op>>8)&7;b=op&255;a=r[d];if(t==0)r[d]=NZ(b);else if(t==1){(void)SUB(a,b);}else if(t==2)r[d]=ADD(a,b);else r[d]=SUB(a,b);}
 else if((op&0xfc00)==0x4000){t=(op>>6)&15;d=op&7;x=r[d];y=r[(op>>3)&7];switch(t){
 case 0:r[d]=NZ(x&y);break;case 1:r[d]=NZ(x^y);break;
 case 2:case 3:case 4:k=y&255;t-=2;shift:if(k){if(t==0){c=k<=32?BIT(x,32-k):0;x=k<32?x<<k:0;}else if(t==1){c=k<=32?BIT(x,k-1):0;x=k<32?x>>k:0;}else{c=k<=32?BIT(x,k-1):BIT(x,31);x=(U)((int32_t)x>>(k<32?k:31));}}r[d]=NZ(x);break;
 case 5:case 6:oldc=c;if(t==6)y=~y;w=(W)x+y+oldc;c=(w>>32)!=0;{int64_t sw=(int64_t)(int32_t)x+(int32_t)y+oldc;v=sw<INT32_MIN||sw>INT32_MAX;}r[d]=NZ((U)w);break;
 case 7:k=y&255;if(k){k%=32;if(k)x=(x>>k)|(x<<(32-k));c=BIT(x,31);}r[d]=NZ(x);break;
 case 8:(void)NZ(x&y);break;case 9:a=0;r[d]=SUB(a,y);break;case 10:(void)SUB(x,y);break;case 11:(void)ADD(x,y);break;case 12:r[d]=NZ(x|y);break;case 13:r[d]=NZ(x*y);break;case 14:r[d]=NZ(x&~y);break;case 15:r[d]=NZ(~y);break;}}
 else if((op&0xfc00)==0x4400){t=(op>>8)&3;d=(op&7)|((op>>4)&8);a=(op>>3)&15;x=a==15?pc+4:r[a];y=d==15?pc+4:r[d];if(t==0){r[d]=y+x;if(d==15)r[d]&=~1u;}else if(t==1){(void)SUB(y,x);}else if(t==2){r[d]=x;if(d==15)r[d]&=~1u;}else{thumb=x&1;r[15]=x&~(thumb?1u:3u);}}
 else if((op&0xf800)==0x4800){a=((pc+4)&~3u)+4*(op&255);r[(op>>8)&7]=READ(a,4);}
 else if((op&0xf000)==0x5000){static const unsigned widths[]={4,2,1,1,4,2,1,2};t=(op>>9)&7;a=r[(op>>3)&7]+r[(op>>6)&7];d=op&7;k=widths[t];if(t<3){WRITE(a,k,r[d]);}else{x=READ(a,k);r[d]=t==3?(U)(int32_t)(int8_t)x:t==7?(U)(int32_t)(int16_t)x:x;}}
 else if((op&0xe000)==0x6000||(op&0xf000)==0x8000){k=(op&0xf000)==0x8000?2:(op&0x1000)?1:4;a=r[(op>>3)&7]+k*((op>>6)&31);d=op&7;if(op&0x800)r[d]=READ(a,k);else{WRITE(a,k,r[d]);}}
 else if((op&0xf000)==0x9000){a=r[13]+4*(op&255);d=(op>>8)&7;if(op&0x800)r[d]=READ(a,4);else{WRITE(a,4,r[d]);}}
 else if((op&0xf000)==0xa000){r[(op>>8)&7]=((op&0x800)?r[13]:(pc+4)&~3u)+4*(op&255);}
 else if((op&0xff00)==0xb000){k=4*(op&127);r[13]+=(op&128)?-k:k;}
 else if((op&0xfe00)==0xb400||(op&0xfe00)==0xbc00){q=op&255;if(op&0x100)q|=(op&0x800)?0x8000:0x4000;if(op&0x800){for(i=0;i<16;i++)if(BIT(q,i)){a=r[13];r[i]=READ(a,4);r[13]+=4;}if(q&0x8000)r[15]&=~1u;}else{j=0;for(i=0;i<16;i++)j+=BIT(q,i);r[13]-=4*j;a=r[13];for(i=0;i<16;i++)if(BIT(q,i)){WRITE(a,4,r[i]);a+=4;}}}
 else if((op&0xf000)==0xc000){d=(op>>8)&7;a=r[d];for(i=0;i<8;i++)if(BIT(op,i)){if(op&0x800)r[i]=READ(a,4);else{WRITE(a,4,r[i]);}a+=4;}if(!(op&0x800)||!BIT(op,d))r[d]=a;}
 else if((op&0xf000)==0xd000){U cond[]={z,!z,c,!c,n,!n,v,!v,c&&!z,!c||z,n==v,n!=v,!z&&n==v,z||n!=v,0,0};t=(op>>8)&15;if(t>=14){r[15]=pc;break;}if(cond[t])r[15]=pc+4+2*(int8_t)op;}
 else if((op&0xf800)==0xf000){a=pc+2;x=READ(a,2);if((x&0xf800)!=0xf800){r[15]=pc;break;}p=((op&2047)<<12)|((x&2047)<<1);if(p&0x400000)p-=0x800000;r[14]=(pc+4)|1;r[15]=pc+4+p;}
 else if((op&0xf800)==0xe000){p=op&2047;if(p&1024)p-=2048;r[15]=pc+4+2*p;}
 else{r[15]=pc;break;}
 if(bad){flags[5]=1;break;}count++;
 }
 flags[0]=n;flags[1]=z;flags[2]=c;flags[3]=v;flags[4]=thumb;return count;
}
