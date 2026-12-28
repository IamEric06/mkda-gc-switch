/* Headless GameCube runtime for translated code: hardware registers, interrupts, disc. Original code. */
#include "generated.h"
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <time.h>
#include <sys/stat.h>
#include <pthread.h>
#ifdef __SWITCH__
#include <switch.h>
#include <stdalign.h>
#define alarm(x) ((void)0)
#define BASE "sdmc:/switch/mkda-gc"
#endif
#ifdef USE_SDL
#define main SDL_main_unused
#undef main
#define SDL_MAIN_HANDLED
#include <SDL.h>
#endif
extern unsigned dolrecomp_call_depth; typedef void(*Fn)(CPUState*); extern Fn chunk_table[]; extern const unsigned chunk_count;
typedef struct{u32 a,z;char n[96];int seen;}Sym; static Sym S[8000]; static int N;
static CPUState c; static u32 SPR[1024]; static unsigned long steps,frames,irqs,fifo; static int secs=30,verbose=1;
static u8 HW[0x10000]; static u8*aram; static const char*root;
typedef struct{char p[300];u32 o,z;int warned;}DF; static DF df[2000]; static int ndf; static unsigned long dreads,dbytes;
#define PH(a) ((a)&0x3fffffff)
static u32 be(const u8*p){return (u32)p[0]<<24|p[1]<<16|p[2]<<8|p[3];}
static u32 h16(u32 o){return HW[o]<<8|HW[o+1];} static void put16(u32 o,u32 v){HW[o]=v>>8;HW[o+1]=v;}
static u32 h32(u32 o){return be(HW+o);} static void s32w(u32 o,u32 v){put16(o,v>>16);put16(o+2,v&65535);}
static Sym*sym(u32 a){int l=0,h=N-1;while(l<=h){int m=(l+h)/2;if(a<S[m].a)h=m-1;else if(a>=S[m].a+S[m].z)l=m+1;else return S+m;}return 0;}
static const char*nm(u32 a){Sym*s=sym(a);return s?s->n:"?";}
/* interrupt cause bits (PI) */
enum{I_DI=4,I_SI=8,I_EXI=16,I_AI=32,I_DSP=64,I_VI=256,I_PET=512,I_PEF=1024};
static int bp_hit(void);static u32 pi(void){u32 r=0x10000;u32 d=h32(0x6000);if(((d>>2)&(d>>1)&1)||((d>>4)&(d>>3)&1)||((d>>6)&(d>>5)&1))r|=I_DI;
 for(int i=0;i<4;i++){u32 v=h32(0x2030+i*4);if((v>>31)&(v>>28)&1)r|=I_VI;}
 u32 s=h16(0x500a);if(((s>>3)&(s>>4)&1)||((s>>5)&(s>>6)&1)||((s>>7)&(s>>8)&1))r|=I_DSP;
 for(int i=0;i<3;i++){u32 e=h32(0x6800+i*0x14);if(((e>>1)&e&1)||((e>>3)&(e>>2)&1))r|=I_EXI;}
 {u32 k=h16(2);if((k&0x22)==0x22&&bp_hit())r|=0x800;}u32 q=h32(0x6434);if((q>>31)&(q>>30)&1)r|=I_SI;
 u32 p=h16(0x100a);if((p>>2)&p&1)r|=I_PET;if((p>>3)&(p>>1)&1)r|=I_PEF;return r;}
/* ---- disc from extracted folder ---- */
static void fst_load(const char*f){FILE*h=fopen(f,"rb");static u8 b[1<<20];int n=fread(b,1,sizeof b,h);fclose(h);u32 cnt=be(b+8);const char*nt=(char*)b+cnt*12;
 u32 end[32];char pre[32][300]={""};int sp=0;end[0]=cnt;for(u32 i=1;i<cnt;i++){while(sp&&i>=end[sp])sp--;u32 k=be(b+i*12);char t[300];snprintf(t,300,"%.180s%.100s",pre[sp],nt+(k&0xffffff));
  if(k>>24){if(sp<31){sp++;end[sp]=be(b+i*12+8);snprintf(pre[sp],300,"%.290s/",t);}}else if(ndf<2000){strcpy(df[ndf].p,t);df[ndf].o=be(b+i*12+4);df[ndf++].z=be(b+i*12+8);}}}
static void part(const char*p,u32 fo,u8*d,u32 n){static struct{char p[300];FILE*h;unsigned long t;}C[10];static unsigned long tick;int k=0;for(int i=0;i<10;i++){if(C[i].h&&!strcmp(C[i].p,p)){k=i;goto got;}if(C[i].t<C[k].t)k=i;}{char f[700];snprintf(f,700,"%s/%s",root,p);if(C[k].h)fclose(C[k].h);C[k].h=fopen(f,"rb");C[k].t=0;if(!C[k].h)return;snprintf(C[k].p,300,"%s",p);}
 got:C[k].t=++tick;fseek(C[k].h,fo,SEEK_SET);if(fread(d,1,n,C[k].h)){}}
static struct{unsigned long f;u32 o,n;}lr_[12];static unsigned long boost_to;static void dread(u32 o,u8*d,u32 n){memset(d,0,n);lr_[dreads%12].f=frames;lr_[dreads%12].o=o;lr_[dreads%12].n=n;dreads++;dbytes+=n;if(o<0x440)part("sys/boot.bin",o,d,n);
 for(int i=0;i<ndf;i++){DF*f=df+i;if(o<f->o+f->z&&f->o<o+n){u32 s=o>f->o?o:f->o,e=o+n<f->o+f->z?o+n:f->o+f->z;char q[700];snprintf(q,700,"%s/files/%s",root,f->p);
  if(!strncmp(f->p,"moviesgc",8))boost_to=frames+100;else if(!strncmp(f->p,"artgc",5))boost_to=frames+20;if(!f->warned++){printf("[disc] %s%s\n",f->p,access(q,R_OK)?"  ** MISSING HERE **":"");}
  snprintf(q,700,"files/%s",f->p);part(q,s-f->o,d+(s-o),e-s);}}}
static u64 di_due;static u32 di_last;static void di_done(void);
/* the drive needs time to seek and read; the game's sound streaming depends on it */
static void di_go(void){u32 cmd=HW[0x6008],o=h32(0x600c)<<2,n=h32(0x6018);static int seek=-1,mbs;if(seek<0){seek=getenv("MKDA_SEEK")?atoi(getenv("MKDA_SEEK")):25;mbs=getenv("MKDA_MBS")?atoi(getenv("MKDA_MBS")):6;}u64 t=2000;if(cmd==0xA8){t+=(u64)n*405/(10*mbs);if(o!=di_last)t+=(u64)seek*40500;di_last=o+n;}if(!seek)t=0;di_due=c.timebase+t;if(!t)di_done();}
static void di_done(void){di_due=0;u32 cmd=HW[0x6008],o=h32(0x600c)<<2,ma=PH(h32(0x6014)),n=h32(0x6018);
 if(cmd==0xA8){if(HW[0x600b]==0x40)o=0;if(ma+n<=c.ram_size)dread(o,c.ram+ma,n);}else if(cmd==0x12){if(ma+n<=c.ram_size)memset(c.ram+ma,0,n);}
 s32w(0x6020,0);s32w(0x6018,0);s32w(0x601c,h32(0x601c)&~1u);s32w(0x6000,h32(0x6000)|0x10);}
/* ---- EXI: SRAM/RTC + console UART ---- */
static u32 xcmd[3];static int xn[3];static u8 sram[64];static char line[512];static int ln;
static void uart(u8 b){if(b=='\r')b='\n';if(b=='\n'||ln>500){line[ln]=0;if(ln)printf("[game] %s\n",line);ln=0;}else if(b>=32)line[ln++]=b;}
/* ---- memory card in slot A: a 16 Mbit card kept in save/card_a.raw ---- */
enum{CARDSZ=2<<20,SEC=8192};static u8*card;static u8 cb[160];static int cn,cint,cdirty;static unsigned long csaved;static char cpath[400];
static void csum(const u8*p,int n,u8*o){u16 a=0,b=0;for(int i=0;i<n;i+=2){u16 v=p[i]<<8|p[i+1];a+=v;b+=(u16)~v;}if(a==0xffff)a=0;if(b==0xffff)b=0;o[0]=a>>8;o[1]=a;o[2]=b>>8;o[3]=b;}
static void card_format(void){memset(card,0xff,CARDSZ);u8*h=card;memset(h,0,512);u32 r=0;for(int i=0;i<12;i++){r=(r*1103515245u+12345u)>>16;h[i]=(u8)r;r=((r*1103515245u+12345u)>>16)&0x7fff;}h[34]=0;h[35]=CARDSZ>>17;csum(h,508,h+508);
 for(int k=1;k<3;k++){u8*d=card+k*SEC;d[0x1ffa]=0;d[0x1ffb]=k-1;csum(d,0x1ffc,d+0x1ffc);}int bl=CARDSZ/SEC;for(int k=3;k<5;k++){u8*f=card+k*SEC;memset(f,0,SEC);f[5]=k-3;f[6]=(bl-5)>>8;f[7]=bl-5;f[9]=4;csum(f+4,0x1ffc,f);}}
static void card_save(void){if(!cdirty)return;char t[420];snprintf(t,420,"%s.tmp",cpath);FILE*f=fopen(t,"wb");if(!f){printf("[card] cannot write %s\n",t);cdirty=0;return;}size_t n=fwrite(card,1,CARDSZ,f);if(fclose(f)==0&&n==CARDSZ){remove(cpath);if(rename(t,cpath)==0){cdirty=0;printf("[card] saved\n");}}}
static void card_open(const char*dir){snprintf(cpath,400,"%s/card_a.raw",dir);card=malloc(CARDSZ);FILE*f=fopen(cpath,"rb");if(f){size_t n=fread(card,1,CARDSZ,f);fclose(f);if(n==CARDSZ){printf("[card] loaded %s\n",cpath);return;}char b[440];snprintf(b,440,"%s.bad",cpath);rename(cpath,b);printf("[card] damaged file kept as %s\n",b);}card_format();cdirty=1;card_save();printf("[card] new card created\n");}
static u32 caddr(void){return ((cb[1]&0x7f)<<17|cb[2]<<9|(cb[3]&3)<<7|(cb[4]&0x7f))&(CARDSZ-1);}static u32 crd;
static u8 card_rd(void){u32 k=crd++;switch(cb[0]){case 0x00:{static const u8 id[4]={0,0,0,0x10};return id[k&3];}case 0x85:{static const u8 id[2]={0xc2,0x21};return id[k&1];}case 0x83:return 0x41;case 0x52:return card[(caddr()+k)&(CARDSZ-1)];}return 0xff;}
static void card_wr(u8 v){if(cn<160)cb[cn]=v;cn++;}
static void card_end(void){int done=0;if(cb[0]==0x81&&cn>1)cint=cb[1]&1;else if(cb[0]==0xf1&&cn>=3){u32 a=((cb[1]&0x7f)<<17|cb[2]<<9)&(CARDSZ-1)&~(SEC-1);memset(card+a,0xff,SEC);done=1;}else if(cb[0]==0xf4&&cn>=3){memset(card,0xff,CARDSZ);done=1;}else if(cb[0]==0xf2&&cn>5){u32 a=caddr();int n=(cn>160?160:cn)-5;for(int i=0;i<n&&i<128;i++)card[(a&~127u)|((a+i)&127)]=cb[5+i];done=1;}
 if(done){cdirty=1;csaved=frames;if(cint)s32w(0x6800,h32(0x6800)|2);}cn=crd=0;cb[0]=0xff;}
static void exi_go(int ch){if(ch==0&&card&&((h32(0x6800)>>7)&7)==1){u32 cr=h32(0x680c);int wr=(cr>>2)&3,dma=(cr>>1)&1;u32 len=dma?h32(0x6808):((cr>>4)&3)+1,a=PH(h32(0x6804));for(u32 i=0;i<len;i++){u8*m=dma?c.ram+(a+i)%c.ram_size:HW+0x6810+i;if(wr==1)card_wr(*m);else *m=card_rd();}s32w(0x680c,cr&~1u);s32w(0x6800,h32(0x6800)|8);return;}u32 b=0x6800+ch*0x14,cr=h32(b+12),cs=(h32(b)>>7)&7;int wr=(cr>>2)&3,dma=(cr>>1)&1;u32 len=dma?h32(b+8):((cr>>4)&3)+1;
 if(!cs||ch||cs!=2){if(wr!=1&&!dma)s32w(b+16,0);else if(dma&&wr==0){u32 a=PH(h32(b+4));if(a+len<=c.ram_size)memset(c.ram+a,0,len);}}
 else for(u32 i=0;i<len;i++){u32 a=PH(h32(b+4))+i;if(wr==1){u8 v=dma?c.ram[a%c.ram_size]:HW[b+16+i];if(xn[ch]<4){xcmd[ch]=xcmd[ch]<<8|v;xn[ch]++;}else{u32 r=xcmd[ch]&0x7fffffff;if((r>>8)==0x200100)uart(v);else if(r>=0x200001<<8&&r<0x200002<<8);else if(xcmd[ch]>>31&&(r>>8)==0x200001){}}}
  else{u32 r=xcmd[ch]&0x7fffffff,k=xn[ch]++-4;u8 v=0;if((r>>8)==0x200001||(r&0xffffff00)==0x20000100)v=sram[k&63];else if((r&0xffffff00)==0x20000000){u32 t=(u32)(time(0)-946684800);v=t>>(24-8*(k&3));}
   if(dma)c.ram[a%c.ram_size]=v;else HW[b+16+i]=v;}}
 s32w(b+12,cr&~1u);s32w(b,h32(b)|8);}
/* ---- registers ---- */
static int dspst;static u32 mq[16];static int mr_,mw;static void mailq(u32 v){mq[mw++&15]=v;}static void mail(u32 v){mailq(v);put16(0x500a,h16(0x500a)|0x80);}
static u32 pad_now(void);static u32 pad2_now(void);static u32 pad_live(int);static int p2on;static u64 aib; static u32 aic; static u32 airate(void){return h32(0x6c00)&2?844:1266;}
static u32 aicnt(void){return aic+((h32(0x6c00)&1)?(u32)((c.timebase-aib)/airate()):0);}
static int gth,evt;static void sigs(void);static u32 qh,qt;static int bp_hit(void);
#define LD(x) __atomic_load_n(&(x),__ATOMIC_SEQ_CST)
static u64 rd(CPUState*x,u32 a,u8 s){x->timebase+=12;u32 p=PH(a);if((p&0xfffff0)==0x1000)sigs();if((p>>16)!=0x0C00){if((a>>28)==0xE){return 0;}return 0;}u32 o=p&0xffff;
 if(o==0x3000||(o==0x3002))s32w(0x3000,pi());if(o==0x302C)s32w(o,0x20000000);
 if(o==0x202C)put16(o,1+(x->timebase/2592)%313*2/2); 
 if(o==0x5000)HW[o]&=0x7f;if(o==0x6c08)s32w(o,aicnt());if(o==0x6438)s32w(o,h32(o)|0x20000000|(p2on?0x00200000:h32(0x6430)&0x40?0x00080000:0));if(o==0x6404)s32w(o,(0x0080u|pad_now()|pad_live(0))<<16|pad_live(1));if(o==0x6408)s32w(o,pad_live(2)<<16|pad_live(3));if(o==0x6410)s32w(o,pad_live(4)|(p2on?pad2_now()<<16:0));if(o==0x6414)s32w(o,pad_live(5));
 if(o==0x5004){if(mr_!=mw)s32w(0x5004,mq[mr_&15]|0x80000000u);else HW[o]&=0x7f;}
 if(o==0x5016)put16(o,h16(o)|1);
 u64 v=0;for(int i=0;i<s;i++)v=v<<8|HW[(o+i)&0xffff];if((o==0x5006||(o==0x5004&&s==4))&&mr_!=mw){mr_++;HW[0x5004]&=0x7f;}
 if(o==0)v=(!gth||LD(qt)==qh?0x0c:0)|((h16(2)&2)&&bp_hit()?0x10:0);if(o==0x38||o==0x34)v=h32(0x3014)&0xffff;if(o==0x3a||o==0x36)v=(h32(0x3014)>>16)&0x3fff;if(o==0x30||o==0x32)v=0;return v;}
/* ---- graphics on its own core: the game writes commands into a ring, the other thread draws ---- */
enum{QN=1<<16};static int gth;static u8(*Qb)[32];static u8*Qt;static u32 qh,qt,bp_tgt;static int qsleep,gwait,qstop,sig_any,sig_fin,sig_tok,sig_tokv,gxhz=50;static int evt=1;static double gxbusy;
static pthread_mutex_t qm=PTHREAD_MUTEX_INITIALIZER;static pthread_cond_t qc=PTHREAD_COND_INITIALIZER,qd=PTHREAD_COND_INITIALIZER;
#define LD(x) __atomic_load_n(&(x),__ATOMIC_SEQ_CST)
#define ST(x,v) __atomic_store_n(&(x),v,__ATOMIC_SEQ_CST)
static void cwait(pthread_cond_t*k,int us){struct timespec t;clock_gettime(CLOCK_REALTIME,&t);t.tv_nsec+=us*1000L;if(t.tv_nsec>=1000000000L){t.tv_nsec-=1000000000L;t.tv_sec++;}pthread_cond_timedwait(k,&qm,&t);}
static void qpush(int type,const u8*b){u32 h=qh;while(h-LD(qt)>=QN)usleep(100);memcpy(Qb[h%QN],b,32);Qt[h%QN]=type;ST(qh,h+1);if(LD(qsleep)){pthread_mutex_lock(&qm);pthread_cond_signal(&qc);pthread_mutex_unlock(&qm);}}
static int bp_hit(void){return !gth||(s32)(LD(qt)-bp_tgt)>=0;}
static void sigs(void){if(!gth||!LD(sig_any))return;ST(sig_any,0);if(__atomic_exchange_n(&sig_tok,0,__ATOMIC_SEQ_CST)){put16(0x100a,h16(0x100a)|4);}put16(0x100e,LD(sig_tokv));if(__atomic_exchange_n(&sig_fin,0,__ATOMIC_SEQ_CST))put16(0x100a,h16(0x100a)|8);evt=1;}
static u32 m2d;void snd_list(u32);extern u8*snd_aram;extern unsigned long snd_lists,snd_voices,snd_unknown;extern u8*gx_ram;u8*gx_ram;u32 gx_ram_size;void gx_write(uint64_t,int);void gx_writebuf(const u8*,int);extern unsigned long gl_draws,gl_uploads;void gx_newframe(void);extern int gx_draw;extern unsigned long gx_prims,gx_verts,gx_bad,gx_copies,gx_texcopies,gx_pix;
static u32 pad_now(void){/* script: list of frame:buttons(hex) held for 6 frames */static const char*z;static int in;static u32 v;static unsigned long at=~0ul;if(!in){in=1;z=getenv("MKDA_PAD");}if(!z||at==frames)return v;at=frames;v=0;for(const char*q=z;*q;){char*e;unsigned f=strtoul(q,&e,10);if(*e!=':')break;unsigned b=strtoul(e+1,&e,16);if(frames>=f&&frames<f+6){v=b;break;}if(*e!=',')break;q=e+1;}return v;}
static u32 pad2_now(void){/* script: list of frame:buttons(hex) held for 6 frames */static const char*z;static int in;static u32 v;static unsigned long at=~0ul;if(!in){in=1;z=getenv("MKDA_PAD2");}if(!z||at==frames)return v;at=frames;v=0;for(const char*q=z;*q;){char*e;unsigned f=strtoul(q,&e,10);if(*e!=':')break;unsigned b=strtoul(e+1,&e,16);if(frames>=f&&frames<f+6){v=b;break;}if(*e!=',')break;q=e+1;}return v;}
static int shot_from=100,shot_step=100;static const char*shot_dir;
static int late;static int headless;static unsigned long shown;static double now(void);
void gx_signal(int k,u32 v){if(gth&&k<3){if(k==0)ST(sig_fin,1);else{ST(sig_tokv,(int)v);if(k==1)ST(sig_tok,1);}ST(sig_any,1);if(LD(gwait)){pthread_mutex_lock(&qm);pthread_cond_signal(&qd);pthread_mutex_unlock(&qm);}return;}
 if(k==0)put16(0x100a,h16(0x100a)|8);else if(k==1){put16(0x100e,v);put16(0x100a,h16(0x100a)|4);}else if(k==2)put16(0x100e,v);
 else if(k==3){static int sk;gx_newframe();if(headless&&!shot_dir)gx_draw=0;else if(gth){static double debt,lb;double u=gxbusy-lb;lb=gxbusy;debt+=u-.97/gxhz;if(debt<0)debt=0;if(debt>.08)debt=.08;if(debt>.010&&sk<3&&!getenv("MKDA_FAST")){gx_draw=0;sk++;}else{gx_draw=1;sk=0;shown++;}}else if(late&&sk<3){gx_draw=0;sk++;}else{gx_draw=1;sk=0;shown++;}}}
static u32 lastx,lastn;static int late;
static u32 bmpn;static void bmp(const u8*px,int w,int h){char f[600];snprintf(f,600,"%s/picture_%05lu.bmp",shot_dir,gth?(unsigned long)bmpn:frames);FILE*o=fopen(f,"wb");if(!o)return;u32 rs=(w*3+3)&~3,sz=54+rs*h;u8 hd[54]={'B','M'};
 #define L4(i,v) {u32 q_=(v);hd[i]=q_;hd[i+1]=q_>>8;hd[i+2]=q_>>16;hd[i+3]=q_>>24;}
 L4(2,sz)L4(10,54)L4(14,40)L4(18,w)L4(22,h)hd[26]=1;hd[28]=24;L4(34,rs*h)fwrite(hd,1,54,o);u8 row[2200]={0};for(int y=h-1;y>=0;y--){for(int x=0;x<w;x++){const u8*q=px+(y*w+x)*4;row[x*3]=q[0];row[x*3+1]=q[1];row[x*3+2]=q[2];}fwrite(row,1,rs,o);}fclose(o);}
/* the finished picture goes to RAM as YUYV like on the console, so videos and 3D share one display path */
void gx_frame_out(u8*p,int w,int h,int st,u32 xfb,u32 pitch,int lines){if(!pitch)pitch=1280;if(lines>600)lines=600;if(xfb+(u32)lines*pitch>c.ram_size)return;for(int j=0;j<lines;j++){u8*o=c.ram+xfb+j*pitch,*q=p+(j*h/lines)*st;for(int x=0;x+1<w;x+=2,o+=4,q+=8){int r=q[0],g=q[1],b=q[2],R=q[4],G=q[5],B=q[6];o[0]=(66*r+129*g+25*b+4224)>>8;o[2]=(66*R+129*G+25*B+4224)>>8;r=(r+R)/2;g=(g+G)/2;b=(b+B)/2;o[1]=(-38*r-74*g+112*b+32896)>>8;o[3]=(112*r-94*g-18*b+32896)>>8;}}lastx=xfb;lastn=lines*pitch;}
void gx_frame_skip(u32 x){if(lastn&&x!=lastx&&x+lastn<=c.ram_size){memmove(c.ram+x,c.ram+lastx,lastn);lastx=x;}}
static u8 screen[640*576*4];static int scrh=480;static int clampb(int v){return v<0?0:v>255?255:v;}
static void scan_out(void){u32 t=h32(0x201c),bt=h32(0x2024);u32 a=(t&0xffffff)<<((t>>28&1)*5),b=(bt&0xffffff)<<((t>>28&1)*5);if(!a||(h16(0x2002)&1)==0)return;if(b&&b<a)a=b;int pal=((h16(0x2002)>>8)&3)==1;int acv=(h16(0x2000)>>4)&0x3ff;scrh=acv*2;if(scrh<200||scrh>576)scrh=pal?574:480;if(a+(u32)scrh*1280>c.ram_size)return;
 for(int y=0;y<scrh;y++){const u8*s=c.ram+a+y*1280;u8*o=screen+y*2560;for(int x=0;x<640;x+=2,s+=4)for(int k=0;k<2;k++,o+=4){int Y=298*(s[k*2]-16),U=s[1]-128,V=s[3]-128;o[2]=clampb((Y+409*V+128)>>8);o[1]=clampb((Y-100*U-208*V+128)>>8);o[0]=clampb((Y+516*U+128)>>8);o[3]=255;}}}
static double waited;static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static void done(const char*);static u32 kbut,kstick=0x8080,kc_=0x8080,ktrig;static int speed_ok=1;
static u32 p2raw,kbut2,kstick2=0x8080,kc2_=0x8080,ktrig2,p2h=0x80000000u,p2l;
#ifdef USE_SDL
static SDL_Window*win;static SDL_Renderer*ren;static SDL_Texture*stx;static SDL_GameController*gp;
static SDL_GLContext glc;static int glw;int gl_init(void*);void gl_warm(void);void gl_stats(char*,int);int gl_present(u32,u8*,int);static int ren_ready(void){return ren!=0||glw;}
static void win_open(void){SDL_SetMainReady();if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO
#ifndef __SWITCH__
 |SDL_INIT_GAMECONTROLLER
#endif
 )){printf("[window] %s\n",SDL_GetError());return;}if(!getenv("MKDA_SOFT")){SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,3);SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE);SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS,SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);
  win=SDL_CreateWindow("MKDA test",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,getenv("MKDA_SMALL")?640:960,getenv("MKDA_SMALL")?480:720,SDL_WINDOW_RESIZABLE|SDL_WINDOW_OPENGL|SDL_WINDOW_ALLOW_HIGHDPI);if(win&&(glc=SDL_GL_CreateContext(win))){SDL_GL_SetSwapInterval(0);if(gl_init(win)){glw=1;gl_warm();return;}}printf("[window] OpenGL not available (%s), using the slow renderer\n",SDL_GetError());if(win)SDL_DestroyWindow(win);}
 SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"1");win=SDL_CreateWindow("MKDA test",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,960,720,SDL_WINDOW_RESIZABLE);ren=win?SDL_CreateRenderer(win,-1,0):0;if(!ren){printf("[window] %s\n",SDL_GetError());return;}SDL_RenderSetLogicalSize(ren,960,720);}
static int ax(int a){return SDL_GameControllerGetAxis(gp,a);}static u32 st8(int x,int y){int X=128+x*100/32768,Y=128-y*100/32768;return (u32)X<<8|Y;}
/* the left stick presses the same directions as the d-pad, in eight directions (1 left, 2 right, 4 down, 8 up) */
static int sd_on[4];
static u32 stick_dpad(int x,int y,int*on){long r=(long)x*x+(long)y*y,t=*on?12500:15500;*on=r>t*t;if(!*on)return 0;int ax_=abs(x),ay=abs(y);u32 b=0;if(ax_*1000L>ay*414L)b|=x<0?1:2;if(ay*1000L>ax_*414L)b|=y<0?4:8;return b;}
static void done(const char*);
static void*gx_thread(void*x){SDL_GL_MakeCurrent(win,glc);SDL_GL_SetSwapInterval(0);for(;;){u32 h=LD(qh),t=qt;if(h==t){if(LD(qstop))break;int k=0;while(k++<2000&&LD(qh)==t)__asm__ volatile(""::: "memory");if(LD(qh)!=t)continue;pthread_mutex_lock(&qm);ST(qsleep,1);if(LD(qh)==t){if(LD(gwait))pthread_cond_signal(&qd);cwait(&qc,4000);}ST(qsleep,0);pthread_mutex_unlock(&qm);continue;}
  double b=now();while(t!=h){if(Qt[t%QN]==0){u32 n=1;while(n<128&&t+n!=h&&(t+n)%QN&&Qt[(t+n)%QN]==0)n++;gx_writebuf(Qb[t%QN],32*n);t+=n;}else{u8*e=Qb[t%QN];u32 a,fr;memcpy(&a,e,4);memcpy(&fr,e+8,4);static u8 g[640*480*4];if(h-t<QN/2||e[5]){gl_present(a,e[5]?g:0,e[4]);if(e[5]){bmpn=fr;bmp(g,640,480);}}t++;}ST(qt,t);double q=now();gxbusy+=q-b;b=q;}}
 SDL_GL_MakeCurrent(win,NULL);ST(qstop,2);return 0;}
#ifdef __SWITCH__
static Thread gxt;static void gx_entry(void*x){gx_thread(x);}
#endif
static void gx_start(void){if(!glw)return;
#ifndef __SWITCH__
 if(!getenv("MKDA_THREAD"))return;
#endif
 Qb=malloc(QN*32);Qt=malloc(QN);SDL_GL_MakeCurrent(win,NULL);gth=1;
#ifdef __SWITCH__
 if(R_FAILED(threadCreate(&gxt,gx_entry,NULL,NULL,0x200000,0x2C,1))||R_FAILED(threadStart(&gxt))){gth=0;SDL_GL_MakeCurrent(win,glc);printf("[gx] no second core\n");}else printf("[gx] drawing on core 1\n");
#else
 pthread_t t;pthread_create(&t,0,gx_thread,0);
#endif
}
static void p2_update(void){u32 b=p2raw;if((b&3)==3)b&=~3u;if((b&12)==12)b&=~12u;kbut2=b;ktrig2=((b&0x40)?0xff00:0)|((b&0x20)?0xff:0);
 p2h=p2on?(0x0080u|kbut2)<<16|kstick2:0x80000000u;p2l=kc2_<<16|ktrig2;}
#ifdef __SWITCH__
/* controllers: a Joy-Con pair, a Pro Controller or the console itself (handheld). All of them use the same buttons.
   Player 1 is controller 1 and player 2 is controller 2. With the console in handheld mode plus one more controller,
   whichever of the two presses a button first is player 1, until the console leaves handheld mode. */
static PadState npad[3];/* controller 1, controller 2, handheld */
static u32 pad_read(int i,u32*rs){static const struct{u64 k;u32 b;}w[]={{HidNpadButton_Left,1},{HidNpadButton_Right,2},{HidNpadButton_Down,4},{HidNpadButton_Up,8},{HidNpadButton_R,0x10},{HidNpadButton_ZR,0x20},{HidNpadButton_ZL,0x40},{HidNpadButton_L,0x40},{HidNpadButton_A,0x100},{HidNpadButton_B,0x200},{HidNpadButton_X,0x400},{HidNpadButton_Y,0x800},{HidNpadButton_Plus,0x1000}};
 u64 k=padGetButtons(&npad[i]);u32 b=0;for(unsigned q=0;q<sizeof w/sizeof*w;q++)if(k&w[q].k)b|=w[q].b;
 HidAnalogStickState l=padGetStickPos(&npad[i],0),r=padGetStickPos(&npad[i],1);b|=stick_dpad(l.x,l.y,&sd_on[i]);
 *rs=(u32)(128+r.x*100/32768)<<8|(u32)(128+r.y*100/32768);return b;}
static u32 switch_pads(void){static int in,first=-1,was;if(!in){in=1;padConfigureInput(2,HidNpadStyleSet_NpadFullCtrl);padInitialize(&npad[0],HidNpadIdType_No1);padInitialize(&npad[1],HidNpadIdType_No2);padInitialize(&npad[2],HidNpadIdType_Handheld);}
 u32 b[3],rs[3];int on[3];for(int i=0;i<3;i++){padUpdate(&npad[i]);on[i]=padIsConnected(&npad[i]);b[i]=pad_read(i,&rs[i]);}
 int now=on[0]|on[1]<<1|on[2]<<2,p1,p2;if(now!=was){printf("[pad] connected: controller 1 %s, controller 2 %s, handheld %s\n",on[0]?"yes":"no",on[1]?"yes":"no",on[2]?"yes":"no");was=now;if(!on[2])first=-1;/* a short dropout must not swap the players */}
 if(on[2]&&on[0]!=on[1]){int o=on[0]?0:1;if(first<0&&(b[2]||b[o])){first=b[2]?2:0;printf("[pad] player 1 is %s\n",first==2?"handheld":"the other controller");}p1=first==0?o:2;p2=first==0?2:o;}
 else{p1=0;p2=1;if(on[2]){b[0]|=b[2];if(!on[0])rs[0]=rs[2];}}
 p2on=on[p2];p2raw=p2on?b[p2]:0;kc2_=p2on?rs[p2]:0x8080;kc_=rs[p1];return b[p1];}
#endif
static void win_frame(void){if(!ren&&!glw)return;SDL_Event e;while(SDL_PollEvent(&e)){if(e.type==SDL_QUIT||(e.type==SDL_KEYDOWN&&e.key.keysym.sym==SDLK_ESCAPE))done("window closed");if(e.type==SDL_CONTROLLERDEVICEADDED&&!gp)gp=SDL_GameControllerOpen(e.cdevice.which);if(e.type==SDL_CONTROLLERDEVICEREMOVED&&gp){SDL_GameControllerClose(gp);gp=0;}}
 const u8*k=SDL_GetKeyboardState(0);u32 b=0;static const struct{int k,b;}m[]={{SDL_SCANCODE_LEFT,1},{SDL_SCANCODE_RIGHT,2},{SDL_SCANCODE_DOWN,4},{SDL_SCANCODE_UP,8},{SDL_SCANCODE_E,0x10},{SDL_SCANCODE_W,0x20},{SDL_SCANCODE_Q,0x40},{SDL_SCANCODE_S,0x100},{SDL_SCANCODE_A,0x200},{SDL_SCANCODE_D,0x400},{SDL_SCANCODE_F,0x800},{SDL_SCANCODE_RETURN,0x1000}};
 for(unsigned i=0;i<sizeof m/sizeof*m;i++)if(k[m[i].k])b|=m[i].b;kstick=0x8080;kc_=0x8080;
 if(gp){static const struct{int g,b;}g[]={{SDL_CONTROLLER_BUTTON_DPAD_LEFT,1},{SDL_CONTROLLER_BUTTON_DPAD_RIGHT,2},{SDL_CONTROLLER_BUTTON_DPAD_DOWN,4},{SDL_CONTROLLER_BUTTON_DPAD_UP,8},{SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,0x10},
#ifdef __SWITCH__
 {SDL_CONTROLLER_BUTTON_A,0x100},{SDL_CONTROLLER_BUTTON_B,0x200},{SDL_CONTROLLER_BUTTON_X,0x400},{SDL_CONTROLLER_BUTTON_Y,0x800},
#else
 {SDL_CONTROLLER_BUTTON_A,0x100},{SDL_CONTROLLER_BUTTON_X,0x200},{SDL_CONTROLLER_BUTTON_B,0x400},{SDL_CONTROLLER_BUTTON_Y,0x800},
#endif
 {SDL_CONTROLLER_BUTTON_START,0x1000}};for(unsigned i=0;i<sizeof g/sizeof*g;i++)if(SDL_GameControllerGetButton(gp,g[i].g))b|=g[i].b;b|=stick_dpad(ax(0),-ax(1),&sd_on[0]);kc_=st8(ax(2),ax(3));if(ax(4)>12000)b|=0x40;if(ax(5)>12000)b|=0x20;}

#ifdef __SWITCH__
 b=switch_pads();
 {static u32 lb,lb2;static int nl;if(b!=lb&&b&&nl++<300)printf("[pad] frame %lu buttons %X\n",frames,b);if(p2raw!=lb2&&p2raw&&nl++<300)printf("[pad] frame %lu player 2 buttons %X\n",frames,p2raw);lb=b;lb2=p2raw;}
#else
 {static int in,at,off;if(!in){in=1;const char*e=getenv("MKDA_P2AT");at=e?atoi(e):0;e=getenv("MKDA_P2OFF");off=e?atoi(e):0;}p2on=getenv("MKDA_PAD2")&&frames>=at&&!(off&&frames>=off);}
#endif
 if((b&3)==3)b&=~3u;if((b&12)==12)b&=~12u;
 kbut=b;ktrig=((b&0x40)?0xff00:0)|((b&0x20)?0xff:0);p2_update();
 if(glw){static u8 g[640*480*4];int shot=shot_dir&&frames%shot_step==0;u32 t=h32(0x201c),b=h32(0x2024),a=(t&0xffffff)<<((t>>28&1)*5),a2=(b&0xffffff)<<((t>>28&1)*5);if(a2&&a2<a)a=a2;int bl=!(h16(0x2002)&1);if(gth){u8 e[32]={0};memcpy(e,&a,4);e[4]=bl;e[5]=shot;u32 fr=frames;memcpy(e+8,&fr,4);qpush(1,e);}else{gl_present(a,shot?g:0,bl);if(shot)bmp(g,640,480);}return;}
 static int th;if(!stx||th!=scrh){if(stx)SDL_DestroyTexture(stx);stx=SDL_CreateTexture(ren,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,640,scrh);th=scrh;}SDL_UpdateTexture(stx,0,screen,2560);SDL_RenderClear(ren);SDL_RenderCopy(ren,stx,0,0);SDL_RenderPresent(ren);}
#else
static int glw;static void win_open(void){}static void win_frame(void){}static void gx_start(void){}
#endif
static int glw_on(void){return glw;}static double hitch,hlast;
#ifdef __SWITCH__
/* the processor runs at 1020 MHz by default; the console's own fast setting is 1785 MHz. Put back on exit. */
static ClkrstSession ck;static int ck_on;static u32 ck_was,ck_now;
static void cpu_clock(void){if(ck_on<0)return;if(!ck_on){ck_on=-1;if(!access(BASE "/no-boost.txt",F_OK)){printf("[cpu] fast setting switched off by no-boost.txt\n");return;}if(R_FAILED(clkrstInitialize())||R_FAILED(clkrstOpenSession(&ck,PcvModuleId_CpuBus,3))){printf("[cpu] clock service not available\n");return;}ck_on=1;clkrstGetClockRate(&ck,&ck_was);printf("[cpu] %u MHz at start\n",ck_was/1000000);}
 clkrstGetClockRate(&ck,&ck_now);if(ck_now<1785000000u){Result r=clkrstSetClockRate(&ck,1785000000u);clkrstGetClockRate(&ck,&ck_now);static int n;if(n++<10)printf("[cpu] set to %u MHz (%X)\n",ck_now/1000000,r);}}
static void cpu_restore(void){if(ck_on==1){ck_on=-1;clkrstSetClockRate(&ck,ck_was);clkrstCloseSession(&ck);clkrstExit();}}
#endif

static void gx_stop(void){if(gth&&!LD(qstop)){ST(qstop,1);for(int i=0;i<200&&LD(qstop)!=2;i++)usleep(5000);}}
static void quit_app(void){gx_stop();
#ifdef __SWITCH__
 cpu_restore(); SDL_Quit();exit(0);
#else
 _exit(0);
#endif
}
static FILE*wav;static unsigned long peak,sframes;
static void sound_out(u32 a,u32 n){if(a+n>c.ram_size)return;static s16 o[65536];u32 k=n/4;if(k>32768)k=32768;for(u32 i=0;i<k;i++){const u8*q=c.ram+a+i*4;s16 r=(s16)(q[0]<<8|q[1]),l=(s16)(q[2]<<8|q[3]);o[2*i]=l;o[2*i+1]=r;int m=abs(l)>abs(r)?abs(l):abs(r);if((unsigned)m>peak)peak=m;}sframes+=k;
 if(getenv("MKDA_PCM")){if(!wav)wav=fopen(getenv("MKDA_PCM"),"wb");if(wav)fwrite(o,4,k,wav);}
#ifdef USE_SDL
 static SDL_AudioDeviceID d;static int tried;if(!tried&&ren_ready()){tried=1;SDL_AudioSpec w={0},g;w.freq=32000;w.format=AUDIO_S16SYS;w.channels=2;w.samples=512;d=SDL_OpenAudioDevice(0,0,&w,&g,0);if(d)SDL_PauseAudioDevice(d,0);else printf("[sound] %s\n",SDL_GetError());}
 if(d){u32 q=SDL_GetQueuedAudioSize(d);if(q<32000*4/6){if(q==0){static const s16 z[2*1600];SDL_QueueAudio(d,z,sizeof z);}SDL_QueueAudio(d,o,k*4);}}
#endif
}
static u64 cyc;static int headless;static double t0;static unsigned long f0,shown;
static u32 pad_live(int k){return k==0?kbut:k==1?kstick:k==2?kc_:k==3?ktrig:k==4?p2h:p2l;}
static int glw_on(void);static void vsync(int hz){gxhz=hz;
#ifdef __SWITCH__
 {if(frames%120==0)cpu_clock();if(!appletMainLoop())done("closed by system");}
#endif
 if(cdirty&&frames>csaved+50)card_save();if(!glw_on()){scan_out();if(shot_dir&&frames%shot_step==0)bmp(screen,640,scrh);}if(!headless){{double q=now();if(hlast&&q-hlast>hitch)hitch=q-hlast;hlast=q;}win_frame();if(!t0){t0=now();f0=frames;}double d=t0+(double)(frames-f0)/hz-now();late=d<-.008;if(d>0&&!getenv("MKDA_FAST")){waited+=d;usleep((useconds_t)(d*1e6));}else if(getenv("MKDA_FAST")){t0=now();f0=frames;late=0;}else if(d<-.1){t0=now();f0=frames;}}
 static double tl;static unsigned long lc,lf;double n=now();if(n-tl>5){if(tl){static unsigned long ls;static u64 lcy;static double lw,lgb;printf("[speed] frame %lu: %.0f refreshes/s, made %.0f, SHOWN %.0f pictures/s, busy %.0f%%, game cpu %.0f%%, drawing %.0f%%\n",frames,(frames-lf)/(n-tl),(gx_copies-lc)/(n-tl),(shown-ls)/(n-tl),100-100*(waited-lw)/(n-tl),(cyc-lcy)/4.86e6/((frames-lf)/(double)hz),100*(gxbusy-lgb)/(n-tl));
#ifdef USE_SDL
  if(glw){char g[200];gl_stats(g,200);printf("[video] %s, longest wait %.0f ms",g,hitch*1000);hitch=0;
#ifdef __SWITCH__
   printf(", cpu %u MHz",ck_now/1000000);
#endif
   printf("\n");}
#endif
  lgb=gxbusy;ls=shown;lcy=cyc;lw=waited;}tl=n;lf=frames;lc=gx_copies;fflush(stdout);}}
static void wr(CPUState*x,u32 a,u64 v,u8 s){u32 p=PH(a);if((p>>16)!=0x0C00)return;u32 o=p&0xffff;if(o>=0x8000){fifo+=s;static u8 g[64];static u32 gn;if(s==4){u32 w=__builtin_bswap32((u32)v);memcpy(g+gn,&w,4);gn+=4;}else for(int i=s-1;i>=0;i--)g[gn++]=v>>(8*i);
  while(gn>=32){u32 w0=h32(0x3014)&0x1fffffe0;if(w0+32<=c.ram_size)memcpy(c.ram+w0,g,32);w0=w0==(h32(0x3010)&0x1fffffe0)?h32(0x300c)&0x1fffffe0:w0+32;s32w(0x3014,w0);
   if(h16(2)&0x10){if(gth)qpush(0,g);else gx_writebuf(g,32);}gn-=32;if(gn)memmove(g,g+32,gn);}return;}
 evt=1;
 u32 old=s==2?h16(o):h32(o&~3u);
 if(o==0x6c00){aic=v&32?0:aicnt();aib=c.timebase;v&=~32u;v=(v&~8u)|((old&8)&~v);}
 for(int i=0;i<s;i++)HW[(o+i)&0xffff]=v>>(8*(s-1-i));
 if(o==2&&(v&2)&&!(old&2))bp_tgt=qh;if(o==0x3000){}else if(o==0x100a){u32 st=old&12;put16(o,(v&3)|(st&~v));}
 else if(o>=0x2030&&o<0x2040&&!(o&3)){}
 else if(o==0x6000){u32 st=old&0x54;s32w(o,(v&0x2b)|(st&~v));}else if(o==0x6004)s32w(o,0);
 else if(o==0x601c){if(v&1)di_go();}
 else if(o>=0x6800&&o<0x683c){u32 k=(o-0x6800)%0x14,ch=(o-0x6800)/0x14;if(k==0){u32 st=old&0x80a;if(((v>>7)&7)!=((old>>7)&7)){if(ch==0&&card&&((old>>7)&7)==1)card_end();xn[ch]=0;xcmd[ch]=0;}s32w(o,(v&~0x180au)|(st&~v)|(ch==0&&card?0x1000:0)|(ch==0?h32(o)&2&~(u32)v&(((old>>7)&7)==1&&((v>>7)&7)!=1?2:0):0));}else if(k==12&&(v&1))exi_go(ch);}
 else if(o==0x6434){u32 st=old&0x80000000u;st&=~v;if(v&1)st|=0x80000000u;s32w(o,(v&0x7ffffffeu)|st);if(v&1){int ch=(v>>1)&3;u32 cmd=HW[0x6480];u32 z=h32(0x6438)&~(0x0f000000u>>(8*ch));for(int i=0;i<128;i+=4)s32w(0x6480+i,0);
  int on=ch==0||(ch==1&&p2on);if(on&&(cmd==0||cmd==0xff))s32w(0x6480,0x09000000);else if(on&&(cmd==0x41||cmd==0x42)){s32w(0x6480,0x00808080);s32w(0x6484,0x80800000);}else z|=0x08000000u>>(8*ch);s32w(0x6438,z);}}
 else if(o==0x500a){u32 st=old&0xa8;st&=~v;u32 k=(v&0x0157)|st;if(v&1)k&=~1u;if((old&0x800)&&!(v&0x800)){}k|=v&0x800;put16(o,k);
   if(v&1){dspst=0;mr_=mw;}if(!(v&4)&&!dspst){dspst=1;mailq(0x8071FEED);}}
 else if(o==0x5002||(o==0x5000&&s==4)){u32 m=h32(0x5000);HW[0x5000]&=0x7f;static u32 lm;if(lm==0x80F3D001){m2d=m;mail(0xDCD10000);}else if((lm>>16)==0xBABE){snd_list(m);mail(0xDCD10002);}lm=m;if(verbose>1)printf("[dspmail] %08X\n",m);}
 else if(o==0x502a||(o==0x5028&&s==4)){u32 ct=h32(0x5028),m=PH(h32(0x5020)),r=h32(0x5024),n=ct&0x3ffffff;if(m+n<=c.ram_size&&r+n<=16u<<20){if(ct>>31)memcpy(c.ram+m,aram+r,n);else memcpy(aram+r,c.ram+m,n);}s32w(0x5028,0);put16(0x500a,h16(0x500a)|0x20);}
 }
static u64 dec_at=~0ull;
static u32 sr(CPUState*x,u16 n,u32 a){return n==22?(u32)(dec_at-x->timebase):n==920?x->hid2:n==287?0x83214:n==922?SPR[n]&~1u:SPR[n&1023];}
static void sw(CPUState*x,u16 n,u32 v,u32 a){if(n==22)dec_at=(v>>31)?~0ull:x->timebase+v;SPR[n&1023]=v;if(n==920)x->hid2=v;}
static void cc(CPUState*x,u8 o,u32 e,u32 a){}
static void fb(CPUState*x,u32 r,u32 a){u32 xo=(r>>1)&1023,d=(r>>21)&31,n=((r>>16)&31)|((r>>6)&0x3e0);if(r>>26==31){x->pc=a+4;switch(xo){case 339:x->gpr[d]=sr(x,n,a);return;case 467:sw(x,n,x->gpr[d],a);return;
 case 371:x->gpr[d]=n==269?(u32)(x->timebase>>32):(u32)x->timebase;return;case 595:x->gpr[d]=x->sr[n&15];return;case 210:x->sr[n&15]=x->gpr[d];return;case 54:case 86:case 470:case 982:case 246:case 278:case 598:case 854:return;}}
 x->pc=a;printf("unhandled raw=%08X at %08X\n",r,a);x->exception=0x80000000u;}
static void gstr(u32 a,char*o,int n){int i=0;for(;i<n-1;i++){u32 p=PH(a+i);if(p>=c.ram_size)break;o[i]=c.ram[p];if(!o[i])break;}o[i]=0;}
extern unsigned long gx_copies;static unsigned hot[8000];static bool host(CPUState*x,u32 a){Sym*s=sym(a);if(s&&s->a==a){if(frames>700)hot[s-S]++;if(!s->seen++&&verbose)printf("call %s\n",s->n);if(!strcmp(s->n,"OSReport")||!strcmp(s->n,"OSPanic")){char b[300];gstr(x->gpr[s->n[2]=='P'?5:3],b,300);printf("[%s from %s] %s\n",s->n,nm(x->lr),b);}}return false;}
static unsigned long peak,sframes;static void card_save(void);static bool host_quiet(CPUState*x,u32 a){return false;}
static void quit_app(void);
#ifdef STAGE2
typedef void(*Fn2)(CPUState*restrict,u32);extern const unsigned fn_count;extern const u32 fn_addr[];extern Fn2 const fn_ptr[];uintptr_t rt_stklim;static u16*fidx;unsigned long slow_n;static u32 slow_pc[512];static unsigned slow_c[512];static int nslow;
void slow_entry(CPUState*x,u32 en){slow_n++;for(int i=0;i<512;i++){if(i==nslow){nslow++;slow_pc[i]=en;}if(slow_pc[i]==en){slow_c[i]++;break;}}x->pc=en;unsigned i=en>=0x80005AC0?1+((en-0x80005AC0)>>14):0;if(en<0x80003100||i>=chunk_count)return;chunk_table[i](x);}
void call_ind(CPUState*x,u32 t){u32 i=(t-0x80003100u)>>2;if(i>=(0x8020CD20u-0x80003100u)>>2){x->pc=t;return;}fn_ptr[fidx[i]](x,t);}
void ws8(CPUState*c,u32 a,u8 v){if((a>>16)==0xCC00u)c->external_write(c,a,v,1);else mem_write8(c,a,v);}void ws16(CPUState*c,u32 a,u16 v){if((a>>16)==0xCC00u)c->external_write(c,a,v,2);else mem_write16(c,a,v);}void ws32(CPUState*c,u32 a,u32 v){if((a>>16)==0xCC00u)c->external_write(c,a,v,4);else mem_write32(c,a,v);}
static void stage2(void*sp){fidx=malloc(2*((0x8020CD20u-0x80003100u)>>2));u32 k=0;for(u32 a=0x80003100u;a<0x8020CD20u;a+=4){while(k+1<fn_count&&fn_addr[k+1]<=a)k++;fidx[(a-0x80003100u)>>2]=k;}rt_stklim=(uintptr_t)sp-0x60000;}
#ifdef DHIST
static u32 dh[600000];
#define RUN(i) {if(frames>1000)dh[(p-0x80003100u)>>2]++;fn_ptr[fidx[(p-0x80003100u)>>2]](&c,p);}
#else
#define RUN(i) fn_ptr[fidx[(p-0x80003100u)>>2]](&c,p);
#endif
static void slow_rep(void){
#ifdef DHIST
 unsigned long t=0;for(int i=0;i<600000;i++)t+=dh[i];printf("dispatches %lu\n",t);for(int k=0;k<45;k++){int b=0;for(int i=0;i<600000;i++)if(dh[i]>dh[b])b=i;printf("D %08X %5.2f%% %s\n",0x80003100u+b*4,100.*dh[b]/t,nm(0x80003100u+b*4));dh[b]=0;}
#endif
 printf("slow entries %lu, kinds %d\n",slow_n,nslow);for(int i=0;i<nslow&&i<512;i++)printf("ENTRY %08X %u\n",slow_pc[i],slow_c[i]);}
#else
#define RUN(i) chunk_table[i](&c)
static void stage2(void*s){}static void slow_rep(void){}
#endif
static void done(const char*w){card_save();if(c.pc<0x80003100u){u32 sp=c.gpr[1];printf("[trace] r3=%08X r4=%08X r31=%08X frame %lu:",c.gpr[3],c.gpr[4],c.gpr[31],frames);for(int i=0;i<24&&sp>=0x80000000u&&sp<0x81800000u;i++){u32 l=mem_read32(&c,sp+4);printf(" %08X(%s)",l,nm(l));sp=mem_read32(&c,sp);}printf("\n[regs]");for(int i=0;i<32;i++)printf(" %d:%08X",i,c.gpr[i]);u32 sp1=c.gpr[1];printf("\n[stack]");for(int i=0;i<40;i++)printf(" %08X",mem_read32(&c,sp1+4*i));for(int k=28;k<32;k++){printf("\n[r%d]",k);if(c.gpr[k]>=0x80000000u&&c.gpr[k]<0x817fff00u)for(int i=0;i<48;i++)printf(" %08X",mem_read32(&c,c.gpr[k]+4*i));}printf("\n[object]");for(int i=0;i<16;i++)printf(" %08X",mem_read32(&c,c.gpr[3]+4*i));printf("\n");}if(verbose>=0&&getenv("MKDA_SLOWREP"))slow_rep();printf("STOP %s pc=%08X (%s) lr=%08X (%s) exc=%X srr0=%08X (%s) msr=%X\n",w,c.pc,nm(c.pc),c.lr,nm(c.lr),c.exception,c.srr0,nm(c.srr0),c.msr);
 int k=0;for(int i=0;i<N;i++)k+=!!S[i].seen;printf("steps=%lu functions=%d frames=%lu irqs=%lu disc reads=%lu (%lu bytes) fifo bytes=%lu PI=%X mask=%X DSPCR=%X\n",steps,k,frames,irqs,dreads,dbytes,fifo,pi(),h32(0x3004),h16(0x500a));printf("gfx: primitives=%lu vertices=%lu unknown=%lu pictures=%lu texture copies=%lu pixels=%lu\n",gx_prims,gx_verts,gx_bad,gx_copies,gx_texcopies,gx_pix);printf("sound: lists=%lu voices=%lu unknown=%lu peak=%lu seconds=%.1f\n",snd_lists,snd_voices,snd_unknown,peak,sframes/32000.);printf("HOT:");for(int r=0;r<45;r++){int b=0;for(int i=0;i<N;i++)if(hot[i]>hot[b])b=i;if(!hot[b])break;printf(" %s=%u",S[b].n,hot[b]);hot[b]=0;}
 printf("\nTHREADS:\n");for(u32 t=mem_read32(&c,0x800000DC),k=0;t&&k<20;k++,t=mem_read32(&c,t+0x2fc)){u32 sp=mem_read32(&c,t+4);printf(" %08X state=%u prio=%d queue=%08X srr0=%s :",t,mem_read16(&c,t+0x2c8),(int)mem_read32(&c,t+0x2d0),mem_read32(&c,t+0x2dc),nm(mem_read32(&c,t+0x198)));for(int j=0;j<9&&sp>0x80000000u&&sp<0x81800000u;j++){sp=mem_read32(&c,sp);if(sp<0x80000000u||sp>=0x81800000u)break;printf(" < %s",nm(mem_read32(&c,sp+4)));}printf("\n");}
 printf("last reads:");for(int i=0;i<12;i++)printf(" f%lu:%X+%X",lr_[(dreads+i)%12].f,lr_[(dreads+i)%12].o,lr_[(dreads+i)%12].n);printf("\n");
 fflush(stdout);quit_app();}
static void sg(int s){done(s==SIGALRM?"time up":"crash");}
/* the console's exception stub lives in RAM as data, so do its job here, then enter the game's handler */
static void except(int n){u32 ctx=mem_read32(&c,0x800000D4),h=mem_read32(&c,0x80003000+n*4);if(!ctx||!h)done("exception without handler");
 mem_write32(&c,ctx+12,c.gpr[3]);mem_write32(&c,ctx+16,c.gpr[4]);mem_write32(&c,ctx+20,c.gpr[5]);mem_write16(&c,ctx+0x1a2,mem_read16(&c,ctx+0x1a2)|2);
 mem_write32(&c,ctx+0x80,c.cr);mem_write32(&c,ctx+0x84,c.lr);mem_write32(&c,ctx+0x88,c.ctr);mem_write32(&c,ctx+0x8c,c.xer);mem_write32(&c,ctx+0x198,c.pc);mem_write32(&c,ctx+0x19c,c.msr);
 c.gpr[3]=n;c.gpr[4]=ctx;c.gpr[5]=0;c.srr0=c.pc;c.srr1=c.msr;c.msr=(c.msr&~0xa000u)|0x30;c.pc=h;}
#ifdef __SWITCH__
static void fail(const char*m){consoleInit(NULL);printf("\n  mkda-gc cannot start\n\n  %s\n\n  Press + to exit.\n",m);PadState p;padConfigureInput(1,HidNpadStyleSet_NpadStandard);padInitializeDefault(&p);while(appletMainLoop()){padUpdate(&p);if(padGetButtonsDown(&p)&HidNpadButton_Plus)break;consoleUpdate(NULL);}consoleExit(NULL);exit(0);}
alignas(16) u8 __nx_exception_stack[0x8000];u64 __nx_exception_stack_size=sizeof(__nx_exception_stack);extern char _start[];
void __libnx_exception_handler(ThreadExceptionDump*e){FILE*f=fopen(BASE "/crash.txt","w");if(f){fprintf(f,"error %X\npc +%lX\nlr +%lX\nfault address %lX\nbase %lX\ngame pc %08X lr %08X frame %lu\n",e->error_desc,(unsigned long)(e->pc.x-(u64)_start),(unsigned long)(e->lr.x-(u64)_start),(unsigned long)e->far.x,(unsigned long)(u64)_start,c.pc,c.lr,frames);for(int i=0;i<29;i++)fprintf(f,"x%d %lX\n",i,(unsigned long)e->cpu_gprs[i].x);fclose(f);}svcExitProcess();}
static char*sw_args[]={"mkda-gc",BASE "/game",BASE "/none.map","0","0",NULL};
static void sw_start(void){static const char*need[]={"sys/main.dol","sys/boot.bin","sys/bi2.bin","sys/fst.bin","files/artgc/gameart.ssf"};for(int i=0;i<5;i++){char f[300];snprintf(f,300,"%s/game/%s",BASE,need[i]);if(access(f,R_OK)){static char m[400];snprintf(m,400,"Missing game file:\n  %s",f);fail(m);}}
 if(appletGetAppletType()!=AppletType_Application&&appletGetAppletType()!=AppletType_SystemApplication)fail("Not enough memory in applet mode.\n  Hold R while opening an installed game, then start this from there.");
 mkdir(BASE "/save",0777);setenv("MKDA_SAVE",BASE "/save",1);{char v[8]="1";FILE*f=fopen(BASE "/scale.txt","r");if(f){int k=0;if(fscanf(f,"%d",&k)==1&&k>=1&&k<=3)snprintf(v,8,"%d",k);fclose(f);}setenv("MKDA_SCALE",v,1);}freopen(BASE "/log.txt","w",stdout);dup2(fileno(stdout),fileno(stderr));appletSetMediaPlaybackState(true);}
#endif
int main(int ac,char**av){
#ifdef __SWITCH__
 sw_start();ac=5;av=sw_args;
#endif
 root=av[1];if(ac>3)secs=atoi(av[3]);if(ac>4)verbose=atoi(av[4]);char l[400];FILE*f=fopen(av[2],"r");if(f)while(fgets(l,400,f))if(sscanf(l,"%x %x %*x %*d %95s",&S[N].a,&S[N].z,S[N].n)==3)N++;if(f)fclose(f);
 aram=calloc(1,16<<20);if(!cpu_init(&c))return 1;gx_ram=c.ram;snd_aram=aram;gx_ram_size=c.ram_size;if(ac>5)shot_dir=av[5];if(ac>6)shot_step=atoi(av[6]);static u8 d[8<<20];snprintf(l,400,"%s/sys/main.dol",root);f=fopen(l,"rb");size_t n=fread(d,1,sizeof d,f);fclose(f);
 for(int i=0;i<18;i++){u32 o=be(d+i*4),a=PH(be(d+72+i*4)),z=be(d+144+i*4);if(z&&o+z<=n&&a+z<=c.ram_size)memcpy(c.ram+a,d+o,z);}
 part("sys/boot.bin",0,c.ram,0x20);snprintf(l,400,"%s/sys/fst.bin",root);fst_load(l);f=fopen(l,"rb");fseek(f,0,2);u32 fz=ftell(f);fclose(f);u32 fa=(0x1800000-fz)&~31u,ba=fa-0x2000;part("sys/fst.bin",0,c.ram+fa,fz);part("sys/bi2.bin",0,c.ram+ba,0x2000);
 #define W(a,v) mem_write32(&c,0x80000000+(a),v)
 W(0x20,0x0D15EA5E);W(0x24,1);W(0x28,0x1800000);W(0x2c,3);W(0x34,0x80000000+ba);W(0x38,0x80000000+fa);W(0x3c,fz);W(0xcc,1);W(0xf0,0x1800000);W(0xf4,0x80000000+ba);W(0xf8,162000000);W(0xfc,486000000);W(0xd0,16<<20);
 sram[0x3a]=sram[0x3b]=0xff;sram[0]=sram[1]=0;card_open(getenv("MKDA_SAVE")?getenv("MKDA_SAVE"):".");s32w(0x6800,0x1000);sram[0x13]=0x04;{u16 a=0,b=0;for(int i=0xc;i<0x14;i+=2){u16 v=sram[i]<<8|sram[i+1];a+=v;b+=(u16)~v;}sram[0]=a>>8;sram[1]=a;sram[2]=b>>8;sram[3]=b;}
 c.external_read=rd;c.external_write=wr;c.host_call=verbose?host:host_quiet;c.instruction_fallback=fb;c.spr_read=sr;c.spr_write=sw;c.cache_control=cc;c.msr=0x2032;c.hid2=0xA0000000;c.gpr[1]=0x80000000+ba-0x100;c.pc=be(d+0xe0);
 int fz_=0;(void)fz_;
#ifndef __SWITCH__
 static char st[1<<18];stack_t ss={.ss_sp=st,.ss_size=sizeof st};sigaltstack(&ss,0);struct sigaction sa={0};sa.sa_handler=sg;sa.sa_flags=SA_ONSTACK;sigaction(SIGSEGV,&sa,0);sigaction(SIGFPE,&sa,0);sigaction(SIGBUS,&sa,0);sigaction(SIGALRM,&sa,0);
#endif
 headless=getenv("MKDA_WINDOW")==0;
#ifdef __SWITCH__
 headless=0;
#endif
 stage2(__builtin_frame_address(0));if(!headless){win_open();gx_start();}gx_draw=1;setvbuf(stdout,0,_IOLBF,0);if(secs)alarm(secs);
 u64 nf=810000,aid=0;long dec=0;
 for(;;){
  /* run game code until something needs attention: hardware event, interrupt, waiting loop or exception */
  u64 nx=nf;if(aid<nx&&(h16(0x5036)&0x8000))nx=aid;if(dec_at<nx)nx=dec_at;if(di_due&&di_due<nx)nx=di_due;u32 p;static int idle;
  static struct{u32 pc,lr,ctr,g[32];}an;static int same,anc;int spin=0;
  do{if(c.pc<0x01800000&&c.pc>=0x3100)c.pc|=0x80000000u;p=c.pc;if(verbose)host(&c,p);unsigned i=p>=0x80005AC0?1+((p-0x80005AC0)>>14):0;if(p<0x80003100||i>=chunk_count)done("left translated code");steps++;c.downcount=2000;c.cycle_budget=2000;dolrecomp_call_depth=0;RUN(i)
   {static u32 cy;s64 used=2000-c.downcount;if(used<4)used=4;cyc+=used;cy+=(u32)used;c.timebase+=cy/12;cy%=12;}
   if(p-0x8018B514u<0x200&&c.pc-0x8018B514u<0x200)idle++;else idle=0;
   /* waiting loops: back at the same place with every register unchanged */
   if(c.pc==an.pc&&c.lr==an.lr&&c.ctr==an.ctr&&!memcmp(an.g,c.gpr,sizeof an.g)){anc=0;if(++same>=2)spin=1;}else if(++anc>40){anc=same=0;an.pc=c.pc;an.lr=c.lr;an.ctr=c.ctr;memcpy(an.g,c.gpr,sizeof an.g);}
   if(di_due&&di_due<nx)nx=di_due;if(dec_at<nx)nx=dec_at;
  }while(!c.exception&&c.timebase<nx&&!(evt&&(c.msr&0x8000))&&!spin&&idle<4&&!(gth&&LD(sig_any)));
  if(c.exception){if(c.exception==PPC_EXC_SYSTEM_CALL){c.pc=c.srr0;c.msr=c.srr1;c.exception=0;}else if(c.exception==PPC_EXC_FP_UNAVAILABLE){c.pc=c.srr0;c.msr=c.srr1;c.exception=0;except(7);continue;}else done("exception");}
  if(((idle>=4&&!be(c.ram+0xe4))||spin)&&(c.msr&0x8000)&&(!evt||!(pi()&h32(0x3004)&0x3fff))&&!dec){u64 t=nf;if((h16(0x5036)&0x8000)&&aid>c.timebase&&aid<t)t=aid;if(dec_at<t)t=dec_at;if(di_due&&di_due<t)t=di_due;if(gth&&(LD(qt)!=qh||LD(sig_any))){/* waiting for the graphics thread: let real time pass */double w0=now();if(!LD(sig_any)){pthread_mutex_lock(&qm);ST(gwait,1);if(!LD(sig_any)&&LD(qt)!=qh)cwait(&qd,500);ST(gwait,0);pthread_mutex_unlock(&qm);}double w1=now()-w0;waited+=w1;u64 e=c.timebase+(u64)(w1*40.5e6)+1;if(e<t)t=e;}if(t>c.timebase)c.timebase=t;}
  if(c.timebase>=dec_at){dec_at=~0ull;dec=1;}
  sigs();if(di_due&&c.timebase>=di_due){di_done();evt=1;}
  if(c.timebase>=nf){int hz=((h16(0x2002)>>8)&3)==1?50:60;nf+=40500000/hz;frames++;evt=1;vsync(hz);for(int i=0;i<4;i++){u32 v=h32(0x2030+i*4);if(v>>28&1)s32w(0x2030+i*4,v|0x80000000u);}}
  if((h16(0x5036)&0x8000)&&c.timebase>=aid){sound_out(PH(h32(0x5030))&~31u,(h16(0x5036)&0x7fff)*32);evt=1;aid=c.timebase+(u64)(h16(0x5036)&0x7fff)*10125;put16(0x500a,h16(0x500a)|8);}
  if(c.msr&0x8000){int hit=0;if(evt){if(pi()&h32(0x3004)&0x3fff)hit=1;else if((h16(2)&0x22)!=0x22||bp_hit())evt=0;}if(hit){irqs++;idle=same=0;except(4);}else if(dec){dec=0;idle=same=0;except(8);}}
 }}

