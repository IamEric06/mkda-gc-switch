/* Quick versions of the hottest helpers. Unusual cases go to the exact originals. Original code. */
#ifndef FAST_H
#define FAST_H
#include "cpu/cpu.h"
#include <string.h>
#include <math.h>
#define FI static inline __attribute__((always_inline))
#define RAMOK(c,a,n) ((((a)&0xBFFFFFFFu)-0x80000000u)<=(c)->ram_size-(n))
#define RP(c,a) ((c)->ram+((a)&0x3FFFFFFFu))
FI u32 fr32(CPUState*c,u32 a){if(__builtin_expect(RAMOK(c,a,4),1)){u32 v;memcpy(&v,RP(c,a),4);return __builtin_bswap32(v);}return mem_read32(c,a);}
FI u16 fr16(CPUState*c,u32 a){if(__builtin_expect(RAMOK(c,a,2),1)){u16 v;memcpy(&v,RP(c,a),2);return __builtin_bswap16(v);}return mem_read16(c,a);}
FI u8 fr8(CPUState*c,u32 a){if(__builtin_expect(RAMOK(c,a,1),1))return *RP(c,a);return mem_read8(c,a);}
FI u64 fr64(CPUState*c,u32 a){if(__builtin_expect(RAMOK(c,a,8),1)){u64 v;memcpy(&v,RP(c,a),8);return __builtin_bswap64(v);}return mem_read64(c,a);}
#define WOK(c,a,n) __builtin_expect(RAMOK(c,a,n)&&!(c)->reserve_valid,1)
FI void fw32(CPUState*c,u32 a,u32 v){if(WOK(c,a,4)){v=__builtin_bswap32(v);memcpy(RP(c,a),&v,4);}else if((a>>16)==0xCC00u&&c->external_write)c->external_write(c,a,v,4);else mem_write32(c,a,v);}
FI void fw16(CPUState*c,u32 a,u16 v){if(WOK(c,a,2)){v=__builtin_bswap16(v);memcpy(RP(c,a),&v,2);}else if((a>>16)==0xCC00u&&c->external_write)c->external_write(c,a,v,2);else mem_write16(c,a,v);}
FI void fw8(CPUState*c,u32 a,u8 v){if(WOK(c,a,1))*RP(c,a)=v;else if((a>>16)==0xCC00u&&c->external_write)c->external_write(c,a,v,1);else mem_write8(c,a,v);}
FI void fw64(CPUState*c,u32 a,u64 v){if(WOK(c,a,8)){v=__builtin_bswap64(v);memcpy(RP(c,a),&v,8);}else mem_write64(c,a,v);}
#define f25(v) (v)
FI void ws(CPUState*c,u8 d,f64 r){c->fpr[d]=c->ps1[d]=(f64)(f32)r;}
FI void q_ffadds(CPUState*c,u8 d,u8 a,u8 b){ws(c,d,c->fpr[a]+c->fpr[b]);}
FI void q_ffsubs(CPUState*c,u8 d,u8 a,u8 b){ws(c,d,c->fpr[a]-c->fpr[b]);}
FI void q_ffmuls(CPUState*c,u8 d,u8 a,u8 b){ws(c,d,c->fpr[a]*f25(c->fpr[b]));}
FI void q_ffdivs(CPUState*c,u8 d,u8 a,u8 b){if(c->fpr[b]==0.0)ppc_fdivs(c,d,a,b);else ws(c,d,c->fpr[a]/c->fpr[b]);}
FI void q_ffadd(CPUState*c,u8 d,u8 a,u8 b){c->fpr[d]=c->fpr[a]+c->fpr[b];}
FI void q_ffsub(CPUState*c,u8 d,u8 a,u8 b){c->fpr[d]=c->fpr[a]-c->fpr[b];}
FI void q_ffmul(CPUState*c,u8 d,u8 a,u8 b){c->fpr[d]=c->fpr[a]*c->fpr[b];}
FI void q_ffrsp(CPUState*c,u8 d,u8 b){ws(c,d,c->fpr[b]);}
FI bool q_ffma(CPUState*c,f64 a,f64 m,f64 b,bool single,bool sub,bool neg,f64*o){f64 r=single?(f64)(f32)fma(a,f25(m),sub?-b:b):fma(a,m,sub?-b:b);if(__builtin_expect(r!=r,0))return ppc_fma(c,a,m,b,single,sub,neg,o);*o=neg?-r:r;return true;}
FI void wp(CPUState*c,u8 d,f64 x,f64 y){c->fpr[d]=(f64)(f32)x;c->ps1[d]=(f64)(f32)y;}
FI void fmadds0(CPUState*c,u8 d,u8 a,u8 m,u8 b){f64 k=f25(c->fpr[m]);wp(c,d,fma(c->fpr[a],k,c->fpr[b]),fma(c->ps1[a],k,c->ps1[b]));}
FI void fmadds1(CPUState*c,u8 d,u8 a,u8 m,u8 b){f64 k=f25(c->ps1[m]);wp(c,d,fma(c->fpr[a],k,c->fpr[b]),fma(c->ps1[a],k,c->ps1[b]));}
FI void fpmuls0(CPUState*c,u8 d,u8 a,u8 m){f64 k=f25(c->fpr[m]);wp(c,d,c->fpr[a]*k,c->ps1[a]*k);}
FI void fpmuls1(CPUState*c,u8 d,u8 a,u8 m){f64 k=f25(c->ps1[m]);wp(c,d,c->fpr[a]*k,c->ps1[a]*k);}
FI void fpmul(CPUState*c,u8 d,u8 a,u8 m){wp(c,d,c->fpr[a]*f25(c->fpr[m]),c->ps1[a]*f25(c->ps1[m]));}
FI void fpadd(CPUState*c,u8 d,u8 a,u8 b){wp(c,d,c->fpr[a]+c->fpr[b],c->ps1[a]+c->ps1[b]);}
FI void fpsub(CPUState*c,u8 d,u8 a,u8 b){wp(c,d,c->fpr[a]-c->fpr[b],c->ps1[a]-c->ps1[b]);}
FI void fpmadd(CPUState*c,u8 d,u8 a,u8 m,u8 b,bool sub,bool neg){f64 x=(f64)(f32)fma(c->fpr[a],f25(c->fpr[m]),sub?-c->fpr[b]:c->fpr[b]),y=(f64)(f32)fma(c->ps1[a],f25(c->ps1[m]),sub?-c->ps1[b]:c->ps1[b]);wp(c,d,neg?-x:x,neg?-y:y);}
FI void fpsum0(CPUState*c,u8 d,u8 a,u8 m,u8 b){wp(c,d,c->fpr[a]+c->ps1[b],c->ps1[m]);}
FI void fpsum1(CPUState*c,u8 d,u8 a,u8 m,u8 b){wp(c,d,c->fpr[m],c->fpr[a]+c->ps1[b]);}
FI f64 b2f(u32 v){f32 f;memcpy(&f,&v,4);return (f64)f;}
FI f64 p2(int e){u64 b=(u64)(1023+e)<<52;f64 v;memcpy(&v,&b,8);return v;}
static __attribute__((noinline)) bool fpsql_s(CPUState*c,u8 d,u32 ea,bool w,u8 g,bool ix,u32 cia){u32 q=c->gqr[g&7];u32 t=(q>>16)&7;if(__builtin_expect(!RAMOK(c,ea,8)||(c->hid2&0xA0000000u)!=0xA0000000u||(t==0&&(ea&3))||(t&&t<4),0))return ppc_psq_load(c,d,ea,w,g,ix,cia);
 if(t==0){c->fpr[d]=b2f(fr32(c,ea));c->ps1[d]=w?1.0:b2f(fr32(c,ea+4));return true;}int s=(int)((q>>24)&63);if(s&32)s-=64;f64 k=p2(-s),x,y=1.0;
 switch(t){case 4:x=fr8(c,ea);if(!w)y=fr8(c,ea+1)*k;break;case 5:x=fr16(c,ea);if(!w)y=fr16(c,ea+2)*k;break;case 6:x=(s8)fr8(c,ea);if(!w)y=(s8)fr8(c,ea+1)*k;break;default:x=(s16)fr16(c,ea);if(!w)y=(s16)fr16(c,ea+2)*k;}c->fpr[d]=x*k;c->ps1[d]=y;return true;}
FI int qz(f64 v,int lo,int hi){if(v!=v)return hi;return v<=lo?lo:v>=hi?hi:(int)v;}
static __attribute__((noinline)) bool fpsqs_s(CPUState*c,u8 d,u32 ea,bool w,u8 g,bool ix,u32 cia){u32 q=c->gqr[g&7],t=q&7;if(__builtin_expect((t&&t<4)||(t==0&&(ea&3))||(c->hid2&0xA0000000u)!=0xA0000000u,0))return ppc_psq_store(c,d,ea,w,g,ix,cia);
 if(t==0){f32 x=(f32)c->fpr[d];u32 v;memcpy(&v,&x,4);if(!(v&0x7F800000u))v=0;fw32(c,ea,v);if(!w){x=(f32)c->ps1[d];memcpy(&v,&x,4);if(!(v&0x7F800000u))v=0;fw32(c,ea+4,v);}return true;}
 int s=(int)((q>>8)&63);if(s&32)s-=64;f64 k=p2(s),x=c->fpr[d]*k,y=w?0:c->ps1[d]*k;
 switch(t){case 4:fw8(c,ea,(u8)qz(x,0,255));if(!w)fw8(c,ea+1,(u8)qz(y,0,255));break;case 5:fw16(c,ea,(u16)qz(x,0,65535));if(!w)fw16(c,ea+2,(u16)qz(y,0,65535));break;case 6:fw8(c,ea,(u8)qz(x,-128,127));if(!w)fw8(c,ea+1,(u8)qz(y,-128,127));break;default:fw16(c,ea,(u16)qz(x,-32768,32767));if(!w)fw16(c,ea+2,(u16)qz(y,-32768,32767));}return true;}
FI bool fpsql(CPUState*c,u8 d,u32 ea,bool w,u8 g,bool ix,u32 cia){if(__builtin_expect(!(c->gqr[g&7]&0x70000)&&RAMOK(c,ea,8)&&!(ea&3)&&(c->hid2&0xA0000000u)==0xA0000000u,1)){u64 v;memcpy(&v,RP(c,ea),8);v=__builtin_bswap64(v);c->fpr[d]=b2f((u32)(v>>32));c->ps1[d]=w?1.0:b2f((u32)v);return true;}return fpsql_s(c,d,ea,w,g,ix,cia);}
FI bool fpsqs(CPUState*c,u8 d,u32 ea,bool w,u8 g,bool ix,u32 cia){if(__builtin_expect(!(c->gqr[g&7]&7)&&WOK(c,ea,8)&&!(ea&3)&&(c->hid2&0xA0000000u)==0xA0000000u,1)){f32 x=(f32)c->fpr[d];u32 v;memcpy(&v,&x,4);if(!(v&0x7F800000u))v=0;v=__builtin_bswap32(v);memcpy(RP(c,ea),&v,4);if(!w){x=(f32)c->ps1[d];memcpy(&v,&x,4);if(!(v&0x7F800000u))v=0;v=__builtin_bswap32(v);memcpy(RP(c,ea)+4,&v,4);}return true;}return fpsqs_s(c,d,ea,w,g,ix,cia);}
FI bool fpok(CPUState*c,u32 cia){return __builtin_expect((c->msr&0x2000u)!=0,1)||ppc_fp_available(c,cia);}
FI u32 f2b(f64 v){f32 f=(f32)v;u32 b;memcpy(&b,&f,4);return b;}
FI void qcmp(CPUState*c,u8 f,f64 a,f64 b,bool o){if(__builtin_expect(a!=a||b!=b,0)){ppc_fcmp(c,f,a,b,o);return;}u32 r=a<b?8u:a>b?4u:2u;int sh=28-4*f;c->cr=(c->cr&~(15u<<sh))|r<<sh;c->fpscr=(c->fpscr&~0xF000u)|r<<12;}
#include "generated.h"
#define mem_read32 fr32
#define mem_read16 fr16
#define mem_read8 fr8
#define mem_read64 fr64
#define mem_write32 fw32
#define mem_write16 fw16
#define mem_write8 fw8
#define mem_write64 fw64
#define ppc_fadds q_ffadds
#define ppc_fsubs q_ffsubs
#define ppc_fmuls q_ffmuls
#define ppc_fdivs q_ffdivs
#define ppc_fadd q_ffadd
#define ppc_fsub q_ffsub
#define ppc_fmul q_ffmul
#define ppc_frsp q_ffrsp
#define ppc_fma q_ffma
#define ppc_ps_madds0 fmadds0
#define ppc_ps_madds1 fmadds1
#define ppc_ps_muls0 fpmuls0
#define ppc_ps_muls1 fpmuls1
#define ppc_ps_mul_op fpmul
#define ppc_ps_add_op fpadd
#define ppc_ps_sub_op fpsub
#define ppc_ps_madd_op fpmadd
#define ppc_ps_sum0 fpsum0
#define ppc_ps_sum1 fpsum1
#define ppc_psq_load_inline fpsql
#define ppc_psq_store_inline fpsqs
#define ppc_fp_available_inline fpok
#define dolrecomp_f32_from_bits b2f
#define dolrecomp_f32_to_bits f2b
#define ppc_fcmp qcmp
#endif
