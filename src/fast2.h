/* Support for the second translation stage: game registers live in C locals. Original code. */
#ifndef FAST2_H
#define FAST2_H
#include "cpu/cpu.h"
#include <string.h>
#include <math.h>
#include <stdint.h>
#define FI static inline __attribute__((always_inline))
#define COLD __attribute__((noinline,cold))
typedef void(*Fn2)(CPUState*restrict,u32);
#include "fns.h"
extern uintptr_t rt_stklim; void slow_entry(CPUState*,u32); void call_ind(CPUState*,u32);
#define STK __builtin_expect((uintptr_t)__builtin_frame_address(0)<rt_stklim,0)
#define RSZ 0x01800000u
#define OKA(a,n) __builtin_expect((((a)&0xBFFFFFFFu)-0x80000000u)<=RSZ-(n),1)
#define PA(a) ((a)&0x3FFFFFFFu)
FI u32 r32_(CPUState*c,u8*m,u32 a){if(OKA(a,4)){u32 v;memcpy(&v,m+PA(a),4);return __builtin_bswap32(v);}return mem_read32(c,a);}
FI u16 r16_(CPUState*c,u8*m,u32 a){if(OKA(a,2)){u16 v;memcpy(&v,m+PA(a),2);return __builtin_bswap16(v);}return mem_read16(c,a);}
FI u8 r8_(CPUState*c,u8*m,u32 a){if(OKA(a,1))return m[PA(a)];return mem_read8(c,a);}
FI u64 r64_(CPUState*c,u8*m,u32 a){if(OKA(a,8)){u64 v;memcpy(&v,m+PA(a),8);return __builtin_bswap64(v);}return mem_read64(c,a);}
COLD void ws8(CPUState*,u32,u8);COLD void ws16(CPUState*,u32,u16);COLD void ws32(CPUState*,u32,u32);
FI void w32_(CPUState*c,u8*m,u32 a,u32 v){if(OKA(a,4)){v=__builtin_bswap32(v);memcpy(m+PA(a),&v,4);}else ws32(c,a,v);}
FI void w16_(CPUState*c,u8*m,u32 a,u16 v){if(OKA(a,2)){v=__builtin_bswap16(v);memcpy(m+PA(a),&v,2);}else ws16(c,a,v);}
FI void w8_(CPUState*c,u8*m,u32 a,u8 v){if(OKA(a,1))m[PA(a)]=v;else ws8(c,a,v);}
FI void w64_(CPUState*c,u8*m,u32 a,u64 v){if(OKA(a,8)){v=__builtin_bswap64(v);memcpy(m+PA(a),&v,8);}else mem_write64(c,a,v);}
#define R32(a) r32_(ctx,ram,a)
#define R16(a) r16_(ctx,ram,a)
#define R8(a) r8_(ctx,ram,a)
#define R64(a) r64_(ctx,ram,a)
#define W32(a,v) w32_(ctx,ram,a,v)
#define W16(a,v) w16_(ctx,ram,a,v)
#define W8(a,v) w8_(ctx,ram,a,v)
#define W64(a,v) w64_(ctx,ram,a,v)
#define ROL(v,s) dolrecomp_rotl32(v,s)
FI u32 dolrecomp_rotl32(u32 v,u32 s){s&=31;return v<<s|v>>((32-s)&31);}
#define SG(x) ((f64)(f32)(x))
FI f64 B2F(u32 v){f32 f;memcpy(&f,&v,4);return (f64)f;}
FI u32 F2B(f64 v){f32 f=(f32)v;u32 b;memcpy(&b,&f,4);return b;}
FI f64 B2D(u64 v){f64 f;memcpy(&f,&v,8);return f;}
FI u64 D2B(f64 f){u64 v;memcpy(&v,&f,8);return v;}
FI bool vfma(f64 a,f64 m,f64 b,bool single,bool sub,bool neg,f64*o){f64 r=fma(a,m,sub?-b:b);if(single)r=SG(r);*o=neg?-r:r;return true;}
#define VFMA(c,a,m,b,s,u,n,o) vfma(a,m,b,s,u,n,o)
FI bool vfctiw(f64 v,u64*o){u32 r=v!=v?0x80000000u:v>=2147483647.0?0x7FFFFFFFu:v<=-2147483648.0?0x80000000u:(u32)(s32)v;*o=0xFFF8000000000000ull|r;return true;}
#define VFCTIW(v,o) vfctiw(v,o)
/* packed loads and stores: floats inline, the integer kinds (used by the video player) quickly too */
FI f64 pw2(int e){u64 b=(u64)(1023+e)<<52;f64 v;memcpy(&v,&b,8);return v;}
FI void psql(CPUState*c,u8*m,u8 d,f64*x,f64*y,u32 ea,bool w,u8 g,bool ix,u32 cia){u32 q=c->gqr[g&7]>>16;
 if(__builtin_expect(OKA(ea,8),1)){u32 t=q&7;const u8*p=m+PA(ea);if(__builtin_expect(t==0,1)){u64 v;memcpy(&v,p,8);v=__builtin_bswap64(v);*x=B2F(v>>32);*y=w?1.0:B2F((u32)v);return;}
  if(t>=4){int s=(q>>8)&63;if(s&32)s-=64;f64 k=pw2(-s),a,b=1.0;switch(t){case 4:a=p[0];if(!w)b=p[1]*k;break;case 5:a=(u16)(p[0]<<8|p[1]);if(!w)b=(u16)(p[2]<<8|p[3])*k;break;case 6:a=(s8)p[0];if(!w)b=(s8)p[1]*k;break;default:a=(s16)(p[0]<<8|p[1]);if(!w)b=(s16)(p[2]<<8|p[3])*k;}*x=a*k;*y=b;return;}}
 ppc_psq_load(c,d,ea,w,g,ix,cia);*x=c->fpr[d];*y=c->ps1[d];}
FI int qz(f64 v,int lo,int hi){
#ifdef __aarch64__
 int r;__asm__("fcvtzs %w0,%d1":"=r"(r):"w"(v));return v!=v?hi:r<lo?lo:r>hi?hi:r;
#else
 if(v!=v)return hi;return v<=lo?lo:v>=hi?hi:(int)v;
#endif
}
FI u32 f32z(f64 v){u32 b=F2B(v);return (b&0x7F800000u)?b:0;}
FI void psqs(CPUState*c,u8*m,u8 d,f64 x,f64 y,u32 ea,bool w,u8 g,bool ix,u32 cia){u32 q=c->gqr[g&7],t=q&7;
 if(__builtin_expect(OKA(ea,8),1)){u8*p=m+PA(ea);if(__builtin_expect(t==0,1)){u32 v=__builtin_bswap32(f32z(x));memcpy(p,&v,4);if(!w){v=__builtin_bswap32(f32z(y));memcpy(p+4,&v,4);}return;}
  if(t>=4){int s=(q>>8)&63;if(s&32)s-=64;f64 k=pw2(s);x*=k;y*=k;int a,b;switch(t){case 4:p[0]=qz(x,0,255);if(!w)p[1]=qz(y,0,255);return;case 5:a=qz(x,0,65535);p[0]=a>>8;p[1]=a;if(!w){b=qz(y,0,65535);p[2]=b>>8;p[3]=b;}return;case 6:p[0]=qz(x,-128,127);if(!w)p[1]=qz(y,-128,127);return;default:a=qz(x,-32768,32767);p[0]=a>>8;p[1]=a;if(!w){b=qz(y,-32768,32767);p[2]=b>>8;p[3]=b;}return;}}}
 c->fpr[d]=x;c->ps1[d]=y;ppc_psq_store(c,d,ea,w,g,ix,cia);}
#define PSQL(d,f,p,ea,w,g,ix,cia) psql(ctx,ram,d,&f,&p,ea,w,g,ix,cia)
#define PSQS(d,f,p,ea,w,g,ix,cia) psqs(ctx,ram,d,f,p,ea,w,g,ix,cia)
#define PB(n,s) |(u32)c##n<<s
#define PACKALL ctx->cr=0 PB(0,31)PB(1,30)PB(2,29)PB(3,28)PB(4,27)PB(5,26)PB(6,25)PB(7,24)PB(8,23)PB(9,22)PB(10,21)PB(11,20)PB(12,19)PB(13,18)PB(14,17)PB(15,16)PB(16,15)PB(17,14)PB(18,13)PB(19,12)PB(20,11)PB(21,10)PB(22,9)PB(23,8)PB(24,7)PB(25,6)PB(26,5)PB(27,4)PB(28,3)PB(29,2)PB(30,1)PB(31,0)
#define UB(n,s) c##n=ctx->cr>>s&1;
#define UNPACKALL UB(0,31)UB(1,30)UB(2,29)UB(3,28)UB(4,27)UB(5,26)UB(6,25)UB(7,24)UB(8,23)UB(9,22)UB(10,21)UB(11,20)UB(12,19)UB(13,18)UB(14,17)UB(15,16)UB(16,15)UB(17,14)UB(18,13)UB(19,12)UB(20,11)UB(21,10)UB(22,9)UB(23,8)UB(24,7)UB(25,6)UB(26,5)UB(27,4)UB(28,3)UB(29,2)UB(30,1)UB(31,0)
#endif
