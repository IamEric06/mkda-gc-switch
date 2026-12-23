/* Plain C versions of a few general routines (cache control, memory fill and copy).
   tools/translate.py leaves out every routine that is defined here. Original code. */
#include "fast2.h"
#define RET(k) do{ctx->downcount-=(k);ctx->pc=ctx->lr&~3u;return;}while(0)
#define ENT(a) if(__builtin_expect(en!=a,0)){slow_entry(ctx,en);return;}
#define IN(a,n) (OKA(a,1)&&(u32)(n)<=RSZ&&PA(a)+(u64)(u32)(n)<=RSZ)
/* the cache is not modelled, so there is nothing to write back */
#define CACHE(a) void fn_##a(CPUState*restrict ctx,u32 en){ENT(0x##a##u)RET(20+(ctx->gpr[4]>>7));}
CACHE(80186FFC)CACHE(8018702C)CACHE(80187060)CACHE(80187094)CACHE(801870C4)CACHE(801870F4)
void fn_80170518(CPUState*restrict ctx,u32 en){ENT(0x80170518u)RET(6);}
void fn_80003100(CPUState*restrict ctx,u32 en){ENT(0x80003100u)u32 d=ctx->gpr[3],n=ctx->gpr[5];if(n&&!IN(d,n)){slow_entry(ctx,en);return;}memset(ctx->ram+PA(d),ctx->gpr[4]&255,n);RET(20+n/8);}
static void cpy(CPUState*restrict ctx,u32 en){u32 d=ctx->gpr[3],s=ctx->gpr[4],n=ctx->gpr[5];if(n&&(!IN(d,n)||!IN(s,n))){slow_entry(ctx,en);return;}memmove(ctx->ram+PA(d),ctx->ram+PA(s),n);RET(20+n/4);}
void fn_800031E8(CPUState*restrict ctx,u32 en){ENT(0x800031E8u)cpy(ctx,en);}
void fn_8015CA08(CPUState*restrict ctx,u32 en){ENT(0x8015CA08u)cpy(ctx,en);}
