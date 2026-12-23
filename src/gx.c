/* Small software model of the GameCube graphics chip, for bring-up only. Original code. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <pthread.h>
#include <unistd.h>
typedef uint8_t U8;typedef uint16_t U16;typedef uint32_t U32;typedef uint64_t U64;
extern U8*gx_ram;extern U32 gx_ram_size;void gx_signal(int kind,U32 v);
int gx_draw=0;unsigned long gx_prims,gx_verts,gx_bad,gx_copies,gx_texcopies,gx_pix;
static U32 cp[256],bp[256],xf[0x1100];static U32 bpmask=0xffffff;static int treg[4][4],kreg[4][4];static U8 tmem[1<<20];
#define W 640
#define H 576
static U8 efb[H][W][4];static float zb[H][W];
static U32 b32(const U8*p){return (U32)p[0]<<24|p[1]<<16|p[2]<<8|p[3];}static U32 b16(const U8*p){return p[0]<<8|p[1];}
static float xff(U32 i){float f;memcpy(&f,&xf[i],4);return f;}
static U8 zero32[64];static const U8*ramp(U32 a,U32 n){a&=0x3ffffff;return a+n<=gx_ram_size?gx_ram+a:0;}
/* ---- textures ---- */
typedef struct{U32 k0,k3,kt;int w,h;U8*px;}Tex;static Tex tc[256];static int ntc;typedef struct{U32 a;int w,h;U8*px;}Ov;static Ov ov[64];static int nov;static void flush(void);
void gx_newframe(void){flush();for(int i=0;i<ntc;i++)free(tc[i].px);ntc=0;}
static void c565(U32 v,U8*o){o[0]=(v>>11)*255/31;o[1]=((v>>5)&63)*255/63;o[2]=(v&31)*255/31;o[3]=255;}
static void c5a3(U32 v,U8*o){if(v&0x8000){o[0]=((v>>10)&31)*255/31;o[1]=((v>>5)&31)*255/31;o[2]=(v&31)*255/31;o[3]=255;}else{o[0]=((v>>8)&15)*17;o[1]=((v>>4)&15)*17;o[2]=(v&15)*17;o[3]=((v>>12)&7)*255/7;}}
static void pal(U32 tl,U32 i,U8*o){U32 a=(0x80000+((tl&0x3ff)<<9)+i*2)&0xffffe,v=b16(tmem+a),f=(tl>>10)&3;if(f==0){o[0]=o[1]=o[2]=v&255;o[3]=v>>8;}else if(f==1)c565(v,o);else c5a3(v,o);}
static void decode(U32 a,int f,int w,int h,U32 tl,U8*px){static const U8 bw[16]={8,8,8,4,4,4,4,0,8,8,4,0,0,0,8,0},bh[16]={8,4,4,4,4,4,4,0,8,4,4,0,0,0,8,0};int BW=bw[f],BH=bh[f],bs=f==6?64:32;if(!BW){gx_bad++;return;}
 if(f==6&&!(w&3)&&!(h&3)){const U8*p=ramp(a,w*h*4);if(!p)return;for(int y=0;y<h;y+=4)for(int x=0;x<w;x+=4,p+=64)for(int j=0;j<4;j++){U8*o=px+((y+j)*w+x)*4;const U8*u=p+j*8,*v=u+32;for(int i=0;i<4;i++){o[4*i]=u[2*i+1];o[4*i+1]=v[2*i];o[4*i+2]=v[2*i+1];o[4*i+3]=u[2*i];}}return;}
 if(f==14&&!(w&7)&&!(h&7)){const U8*p=ramp(a,w*h/2);if(!p)return;for(int y=0;y<h;y+=8)for(int x=0;x<w;x+=8)for(int b=0;b<4;b++,p+=8){U32 c0=b16(p),c1=b16(p+2);U8 c[4][4];U32 C[4];c565(c0,c[0]);c565(c1,c[1]);for(int k=0;k<3;k++){if(c0>c1){c[2][k]=(c[0][k]*5+c[1][k]*3)>>3;c[3][k]=(c[0][k]*3+c[1][k]*5)>>3;}else c[2][k]=c[3][k]=(c[0][k]+c[1][k])/2;}c[2][3]=255;c[3][3]=c0>c1?255:0;memcpy(C,c,16);for(int j=0;j<4;j++){U32 v=p[4+j],o[4]={C[v>>6],C[(v>>4)&3],C[(v>>2)&3],C[v&3]};memcpy(px+((y+(b>>1)*4+j)*w+x+(b&1)*4)*4,o,16);}}return;}
 for(int y=0;y<h;y+=BH)for(int x=0;x<w;x+=BW,a+=bs){const U8*p=ramp(a,bs);if(!p)continue;for(int j=0;j<BH;j++)for(int i=0;i<BW;i++){if(x+i>=w||y+j>=h)continue;U8*o=px+((y+j)*w+x+i)*4;int n=j*BW+i;U32 v;
  switch(f){case 0:v=(p[n>>1]>>((n&1)?0:4))&15;o[0]=o[1]=o[2]=o[3]=v*17;break;case 1:o[0]=o[1]=o[2]=o[3]=p[n];break;case 2:o[0]=o[1]=o[2]=(p[n]&15)*17;o[3]=(p[n]>>4)*17;break;
  case 3:o[3]=p[n*2];o[0]=o[1]=o[2]=p[n*2+1];break;case 4:c565(b16(p+n*2),o);break;case 5:c5a3(b16(p+n*2),o);break;case 6:o[3]=p[n*2];o[0]=p[n*2+1];o[1]=p[32+n*2];o[2]=p[33+n*2];break;
  case 8:pal(tl,(p[n>>1]>>((n&1)?0:4))&15,o);break;case 9:pal(tl,p[n],o);break;case 10:pal(tl,b16(p+n*2)&0x3fff,o);break;
  case 14:{const U8*q=p+((j>>2)*2+(i>>2))*8;U32 c0=b16(q),c1=b16(q+2);U8 c[4][4];c565(c0,c[0]);c565(c1,c[1]);for(int k=0;k<3;k++){if(c0>c1){c[2][k]=(c[0][k]*5+c[1][k]*3)>>3;c[3][k]=(c[0][k]*3+c[1][k]*5)>>3;}else c[2][k]=c[3][k]=(c[0][k]+c[1][k])/2;}c[2][3]=255;c[3][3]=c0>c1?255:0;memcpy(o,c[(q[4+(j&3)]>>(6-2*(i&3)))&3],4);}break;}}}
 }
static Tex*tex(int m){int b=(m&4)?0xa0+(m&3):0x80+m;U32 i0=bp[b+8],i3=bp[b+20],tl=bp[b+24];int f=(i0>>20)&15;U32 kt=f>=8&&f<=10?tl:0;
 for(int i=0;i<ntc;i++)if(tc[i].k0==i0&&tc[i].k3==i3&&tc[i].kt==kt)return tc+i;
 Tex*t=tc+ntc++;t->k0=i0;t->k3=i3;t->kt=kt;int w=(i0&1023)+1,h=((i0>>10)&1023)+1;t->w=w;t->h=h;t->px=calloc(w*h,4);
 static const U8 bw[16]={8,8,8,4,4,4,4,0,8,8,4,0,0,0,8,0},bh[16]={8,4,4,4,4,4,4,0,8,4,4,0,0,0,8,0};int BW=bw[f],BH=bh[f],bs=f==6?64:32;if(!BW){gx_bad++;return t;}
 U32 a=i3<<5;for(int i=0;i<nov;i++)if(ov[i].a==a&&ov[i].px){for(int y=0;y<h;y++)for(int x=0;x<w;x++)memcpy(t->px+(y*w+x)*4,ov[i].px+((y*ov[i].h/h)*ov[i].w+x*ov[i].w/w)*4,4);return t;}
 decode(a,f,w,h,tl,t->px);return t;}
static int wrap(int v,int n,int m){if(m==0)return v<0?0:v>=n?n-1:v;if(m==1){v%=n;return v<0?v+n:v;}v%=2*n;if(v<0)v+=2*n;return v<n?v:2*n-1-v;}
static void samp(Tex*t,U32 md,float s,float q,int*o){int lin=(md>>4)&1;float x=s*t->w,y=q*t->h;if(!(fabsf(x)<1e7f))x=0;if(!(fabsf(y)<1e7f))y=0;
 if(!lin){U8*p=t->px+(wrap((int)floorf(y),t->h,(md>>2)&3)*t->w+wrap((int)floorf(x),t->w,md&3))*4;for(int k=0;k<4;k++)o[k]=p[k];return;}
 x-=.5f;y-=.5f;int x0=floorf(x),y0=floorf(y);int fx=(x-x0)*256,fy=(y-y0)*256;int xa=wrap(x0,t->w,md&3),xb=wrap(x0+1,t->w,md&3),ya=wrap(y0,t->h,(md>>2)&3)*t->w,yb=wrap(y0+1,t->h,(md>>2)&3)*t->w;
 for(int k=0;k<4;k++)o[k]=((t->px[(ya+xa)*4+k]*(256-fx)+t->px[(ya+xb)*4+k]*fx)*(256-fy)+(t->px[(yb+xa)*4+k]*(256-fx)+t->px[(yb+xb)*4+k]*fx)*fy)>>16;}
/* ---- vertices ---- */
typedef struct{float x,y,z,w;float c[2][4];float t[8][3];}V;
static int cmpf(int f,int a,int b){switch(f){case 0:return 0;case 1:return a<b;case 2:return a==b;case 3:return a<=b;case 4:return a>b;case 5:return a!=b;case 6:return a>=b;}return 1;}
static int cmpz(int f,float a,float b){switch(f){case 0:return 0;case 1:return a<b;case 2:return a==b;case 3:return a<=b;case 4:return a>b;case 5:return a!=b;case 6:return a>=b;}return 1;}
static int bf(int f,int s,int d,int sa,int da,int src){switch(f){case 0:return 0;case 1:return 255;case 2:return src?d:s;case 3:return 255-(src?d:s);case 4:return sa;case 5:return 255-sa;case 6:return da;}return 255-da;}
typedef struct{U8 tm,tc,ch,st[4],sr[4],ix[4][4],bias[4],sub[4],clamp[4],sc[4],dst[4];int K[4];}Stg;
typedef struct{U32 bp[256];int treg[4][4],kreg[4][4];Tex*tx[8];U32 tmode[8];int ns,nt;Stg g[16];}St;
typedef struct{V a,b,c;int st,x0,x1,y0,y1;float in;}Tri;
static St*sts;static Tri*tris;static int nst,ntri,dirty=1;enum{MST=4096,MTRI=60000};
static __thread const St*S_;
#define bp S_->bp
#define treg S_->treg
#define kreg S_->kreg
static int kc(int s,int k){static const int fr[8]={255,223,191,159,128,96,64,32};if(s<8)return fr[s];if(s>=12&&s<16)return kreg[s-12][k];if(s>=16)return kreg[s&3][(s-16)>>2];return 0;}
static unsigned long pixn[16];static __thread int me;
/* values: 0-15 registers, 16-19 texture, 20-23 lit colour, 24-27 constant, 28=255 29=128 30=0 */
static void prep(St*S){S_=S;for(int i=0;i<S->ns;i++){Stg*g=S->g+i;U32 ce=bp[0xc0+2*i],ae=bp[0xc1+2*i],tr=bp[0x28+i/2]>>((i&1)?12:0),ks=bp[0xf6+i/2]>>((i&1)?10:0);g->tm=(tr>>6)&1?(tr&7):255;g->tc=(tr>>3)&7;g->ch=(tr>>7)&7;
  int ts=(ae>>2)&3,rs=ae&3;for(int k=0;k<4;k++){g->st[k]=(bp[0xf6+ts*2+(k>>1)]>>((k&1)*2))&3;g->sr[k]=(bp[0xf6+rs*2+(k>>1)]>>((k&1)*2))&3;}int kcs=(ks>>4)&31,kas=(ks>>9)&31;for(int k=0;k<3;k++)g->K[k]=kc(kcs,k);g->K[3]=(kas<8||kas>=16)?kc(kas,0):0;
  for(int k=0;k<4;k++){U32 e=k<3?ce:ae;for(int j=0;j<4;j++){int x;if(k<3){int q=(ce>>(12-4*j))&15;x=q<8?((q>>1)*4+((q&1)?3:k)):q==8?16+k:q==9?19:q==10?20+k:q==11?23:q==12?28:q==13?29:q==14?24+k:30;}else{int q=(ae>>(13-3*j))&7;x=q<4?q*4+3:q==4?19:q==5?23:q==6?27:30;}g->ix[k][j]=x;}g->bias[k]=(e>>16)&3;g->sub[k]=(e>>18)&1;g->clamp[k]=(e>>19)&1;g->sc[k]=(e>>20)&3;g->dst[k]=((e>>22)&3)*4+k;}}}
static inline void pixel(const St*S_,int px,int py,float z,int ras[2][4],float tq[8][2]){U32 zm=bp[0x40];int v[31];memcpy(v,treg,64);v[28]=255;v[29]=128;v[30]=0;int(*r)[4]=(int(*)[4])v;
 for(int i=0,ns=S_->ns;i<ns;i++){const Stg*g=S_->g+i;int tb[4]={255,255,255,255};if(g->tm<8&&S_->tx[g->tm])samp(S_->tx[g->tm],S_->tmode[g->tm],tq[g->tc][0],tq[g->tc][1],tb);
  for(int k=0;k<4;k++){v[16+k]=tb[g->st[k]];v[20+k]=g->ch<2?ras[g->ch][g->sr[k]]:0;v[24+k]=g->K[k];}int out[4];
  for(int k=0;k<4;k++){const U8*x=g->ix[k];int A=v[x[0]]&255,B=v[x[1]]&255,C=v[x[2]]&255,d=v[x[3]],bi=g->bias[k],sc=g->sc[k],w;
   if(bi==3){if(sc<3){A=v[g->ix[0][0]]&255;B=v[g->ix[0][1]]&255;if(sc>=1){A|=(v[g->ix[1][0]]&255)<<8;B|=(v[g->ix[1][1]]&255)<<8;}if(sc>=2){A|=(v[g->ix[2][0]]&255)<<16;B|=(v[g->ix[2][1]]&255)<<16;}}w=d+((g->sub[k]?A==B:A>B)?C:0);}
   else{C+=C>>7;int l=A*(256-C)+B*C;if(g->sub[k])l=-l;w=d*256+l+(bi==1?32768:bi==2?-32768:0);if(sc==1)w*=2;else if(sc==2)w*=4;else if(sc==3)w/=2;w=(w+128)>>8;}
   if(g->clamp[k])w=w<0?0:w>255?255:w;else w=w<-1024?-1024:w>1023?1023:w;out[k]=w;}
  for(int k=0;k<4;k++)v[g->dst[k]]=out[k];}
 U32 ac=bp[0xf3];int al=r[0][3]&255,p=cmpf((ac>>16)&7,al,ac&255),q=cmpf((ac>>19)&7,al,(ac>>8)&255),lg=(ac>>22)&3;if(!(lg==0?p&&q:lg==1?p||q:lg==2?p!=q:p==q))return;
 if((zm&1)&&(zm&16))zb[py][px]=z;U32 bl=bp[0x41];U8*d=efb[py][px];int s[4];for(int k=0;k<4;k++)s[k]=r[0][k]<0?0:r[0][k]>255?255:r[0][k];int da=d[3];pixn[me]++;
 for(int k=0;k<4;k++){if(k<3?!(bl&8):!(bl&16))continue;int v=s[k];if(bl&0x800){v=d[k]-s[k];}else if(bl&1){v=(s[k]*bf((bl>>8)&7,s[k],d[k],s[3],da,1)+d[k]*bf((bl>>5)&7,s[k],d[k],s[3],da,0))/255;}else if(bl&2){int op=(bl>>12)&15;if(op==5)continue;if(op==0)v=0;}d[k]=v<0?0:v>255?255:v;}}
static void rast(const Tri*T,int ya,int yb){const V*a=&T->a,*b=&T->b,*c=&T->c;const St*S_=sts+T->st;const U32 zm=bp[0x40];int nt=S_->nt;float in=T->in;
 float ax=(b->y-c->y)*in,bx=(c->y-a->y)*in;int y=T->y0<ya?ya:T->y0,ye=T->y1>yb?yb:T->y1;
 for(;y<=ye;y++){float Y=y+.5f,X=T->x0+.5f;float wa=((b->x-X)*(c->y-Y)-(c->x-X)*(b->y-Y))*in,wb=((c->x-X)*(a->y-Y)-(a->x-X)*(c->y-Y))*in;int in_=0;
 for(int x=T->x0;x<=T->x1;x++,wa+=ax,wb+=bx){float wc=1-wa-wb;if(wa<0||wb<0||wc<0){if(in_)break;continue;}in_=1;float z=wa*a->z+wb*b->z+wc*c->z;if(z<0||z>1)continue;if((zm&1)&&!cmpz((zm>>1)&7,z,zb[y][x]))continue;
  float pa=wa*a->w,pb=wb*b->w,pc=wc*c->w,iw=1/(pa+pb+pc);pa*=iw;pb*=iw;pc*=iw;
  int ras[2][4];float tq[8][2];for(int j=0;j<2;j++)for(int k=0;k<4;k++){float v=pa*a->c[j][k]+pb*b->c[j][k]+pc*c->c[j][k];ras[j][k]=v<0?0:v>255?255:(int)(v+.5f);}
  for(int j=0;j<nt;j++){float q=pa*a->t[j][2]+pb*b->t[j][2]+pc*c->t[j][2];if(q==0)q=1;tq[j][0]=(pa*a->t[j][0]+pb*b->t[j][0]+pc*c->t[j][0])/q;tq[j][1]=(pa*a->t[j][1]+pb*b->t[j][1]+pc*c->t[j][1])/q;}
  for(int j=nt;j<8;j++)tq[j][0]=tq[j][1]=0;pixel(S_,x,y,z,ras,tq);}}}
#undef bp
#undef treg
#undef kreg
static int nth;static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER;static pthread_cond_t cgo=PTHREAD_COND_INITIALIZER,cdn=PTHREAD_COND_INITIALIZER;static int gen,left;
static int nextb;static void work(int id){me=id;for(;;){int b=__atomic_fetch_add(&nextb,1,__ATOMIC_RELAXED)*8;if(b>=H)break;for(int i=0;i<ntri;i++)if(tris[i].y0<b+8&&tris[i].y1>=b)rast(tris+i,b,b+7);}}
static void*wth(void*p){int id=(int)(size_t)p,g=0;for(;;){pthread_mutex_lock(&mu);while(gen==g)pthread_cond_wait(&cgo,&mu);g=gen;pthread_mutex_unlock(&mu);work(id);pthread_mutex_lock(&mu);if(!--left)pthread_cond_signal(&cdn);pthread_mutex_unlock(&mu);}return 0;}
static void setup(void){sts=malloc(sizeof(St)*MST);tris=malloc(sizeof(Tri)*MTRI);
#ifdef __SWITCH__
 nth=3;/* homebrew gets three cores */
#else
 nth=(int)sysconf(_SC_NPROCESSORS_ONLN);
#endif
 if(nth<1)nth=1;if(nth>12)nth=12;for(int i=1;i<nth;i++){pthread_t t;pthread_create(&t,0,wth,(void*)(size_t)i);}}
static void flush(void){if(ntri){pthread_mutex_lock(&mu);left=nth-1;nextb=0;gen++;pthread_cond_broadcast(&cgo);pthread_mutex_unlock(&mu);work(0);pthread_mutex_lock(&mu);while(left)pthread_cond_wait(&cdn,&mu);pthread_mutex_unlock(&mu);}ntri=nst=0;dirty=1;gx_pix=0;for(int i=0;i<16;i++)gx_pix+=pixn[i];}
static void tri(V*a,V*b,V*c){if(!sts)setup();U32 tl=bp[0x20],br=bp[0x21];int ox=(int)((bp[0x59]&0x3ff)<<1)-342,oy=(int)(((bp[0x59]>>10)&0x3ff)<<1)-342;
 int sx0=(int)((tl>>12)&0x7ff)-342-ox,sy0=(int)(tl&0x7ff)-342-oy,sx1=(int)((br>>12)&0x7ff)-342-ox,sy1=(int)(br&0x7ff)-342-oy;if(sx0<0)sx0=0;if(sy0<0)sy0=0;if(sx1>=W)sx1=W-1;if(sy1>=H)sy1=H-1;
 float ar=(b->x-a->x)*(c->y-a->y)-(c->x-a->x)*(b->y-a->y);if(!(fabsf(ar)>1e-6f))return;int cu=(bp[0]>>14)&3;if((cu&1)&&ar<0)return;if((cu&2)&&ar>0)return;
 float mnx=fminf(a->x,fminf(b->x,c->x)),mxx=fmaxf(a->x,fmaxf(b->x,c->x)),mny=fminf(a->y,fminf(b->y,c->y)),mxy=fmaxf(a->y,fmaxf(b->y,c->y));if(!(mxx>=sx0&&mnx<=sx1&&mxy>=sy0&&mny<=sy1))return;
 if(ntri>=MTRI||(dirty&&nst>=MST))flush();if(dirty&&ntc>240)gx_newframe();
 if(dirty){St*S=sts+nst++;memcpy(S->bp,bp,sizeof bp);memcpy(S->treg,treg,sizeof treg);memcpy(S->kreg,kreg,sizeof kreg);memset(S->tx,0,sizeof S->tx);S->ns=((bp[0]>>10)&15)+1;S->nt=bp[0]&15;if(S->nt>8)S->nt=8;
  for(int i=0;i<S->ns;i++){U32 t=bp[0x28+i/2]>>((i&1)?12:0);if(t&64){int m=t&7;S->tx[m]=tex(m);S->tmode[m]=bp[(m&4)?0xa0+(m&3):0x80+m];}}prep(S);dirty=0;}
 Tri*T=tris+ntri++;T->a=*a;T->b=*b;T->c=*c;T->st=nst-1;T->in=1/ar;T->x0=mnx<sx0?sx0:(int)floorf(mnx);T->x1=mxx>sx1?sx1:(int)ceilf(mxx);T->y0=mny<sy0?sy0:(int)floorf(mny);T->y1=mxy>sy1?sy1:(int)ceilf(mxy);}
static V scr(const V*v){V o=*v;float i=1/v->w;o.x=v->x*i*xff(0x101a)+xff(0x101d)-342-(float)((int)((bp[0x59]&0x3ff)<<1)-342);o.y=v->y*i*xff(0x101b)+xff(0x101e)-342-(float)((int)(((bp[0x59]>>10)&0x3ff)<<1)-342);o.x-=1/12.f;o.y-=1/12.f;o.z=(v->z*i*xff(0x101c)+xff(0x101f))/16777215.f;if(o.z>1&&o.z<1.0001f)o.z=1;if(o.z<0&&o.z>-.0001f)o.z=0;o.w=i;return o;}
static void clip(V*a,V*b,V*c){V*in[3]={a,b,c};V out[4];int n=0;const float e=1e-4f;for(int i=0;i<3;i++){V*p=in[i],*q=in[(i+1)%3];/* near plane: z >= -w */float dp=p->z+p->w,dq=q->z+q->w;int ip=dp>=-1e-5f&&p->w>e,iq=dq>=-1e-5f&&q->w>e;if(ip)out[n++]=*p;if(ip!=iq){float t=dp/(dp-dq);if(!(t>=0&&t<=1))t=.5f;V v;float*s=(float*)p,*d=(float*)q,*o=(float*)&v;for(unsigned k=0;k<sizeof(V)/4;k++)o[k]=s[k]+(d[k]-s[k])*t;if(v.w>e)out[n++]=v;}}
 if(n<3)return;V s[4];for(int i=0;i<n;i++)s[i]=scr(out+i);tri(s,s+1,s+2);if(n==4)tri(s,s+2,s+3);}
static const U8 csz[8]={2,3,4,2,3,4,0,0},fsz[8]={1,1,2,2,4,0,0,0};
static void tfmt(int va,int i,int*cnt,int*f,int*sh){U32 A=cp[0x70+va],B=cp[0x80+va],C=cp[0x90+va];switch(i){
 #define TF(R,o) *cnt=(R>>o)&1;*f=(R>>(o+1))&7;*sh=(R>>(o+4))&31;break
 case 0:TF(A,21);case 1:TF(B,0);case 2:TF(B,9);case 3:TF(B,18);case 4:*cnt=(B>>27)&1;*f=(B>>28)&7;*sh=C&31;break;case 5:TF(C,5);case 6:TF(C,14);default:TF(C,23);}}
static int vsize(int va){U32 lo=cp[0x50],hi=cp[0x60],A=cp[0x70+va];int n=0;for(int i=0;i<9;i++)n+=(lo>>i)&1;int d=(lo>>9)&3;n+=d==1?(2+(A&1))*fsz[(A>>1)&7]:d?d-1:0;d=(lo>>11)&3;int nc=(A>>9)&1;n+=d==1?(nc?9:3)*fsz[(A>>10)&7]:d?(d-1)*((nc&&(A>>31))?3:1):0;
 d=(lo>>13)&3;n+=d==1?csz[(A>>14)&7]:d?d-1:0;d=(lo>>15)&3;n+=d==1?csz[(A>>18)&7]:d?d-1:0;for(int i=0;i<8;i++){d=(hi>>(2*i))&3;int c,f,s;tfmt(va,i,&c,&f,&s);n+=d==1?(1+c)*fsz[f]:d?d-1:0;}return n;}
static const U8*attr(const U8**p,int d,int arr,int sz){if(d==1){const U8*r=*p;*p+=sz;return r;}U32 i=d==2?*(*p):b16(*p);*p+=d-1;const U8*r=ramp(cp[0xa0+arr]+i*(cp[0xb0+arr]&255),sz);return r?r:zero32;}
static float comp(const U8*p,int f,int i,int sh){float s=1.f/(1u<<sh);switch(f){case 0:return p[i]*s;case 1:return (int8_t)p[i]*s;case 2:return b16(p+2*i)*s;case 3:return (int16_t)b16(p+2*i)*s;}U32 v=b32(p+4*i);float r;memcpy(&r,&v,4);return r;}
static void color(const U8*p,int f,float*o){U8 c[4]={0,0,0,255};switch(f){case 0:c565(b16(p),c);break;case 1:case 2:memcpy(c,p,3);break;case 3:c[0]=(p[0]>>4)*17;c[1]=(p[0]&15)*17;c[2]=(p[1]>>4)*17;c[3]=(p[1]&15)*17;break;case 4:{U32 v=p[0]<<16|p[1]<<8|p[2];c[0]=(v>>18)*255/63;c[1]=((v>>12)&63)*255/63;c[2]=((v>>6)&63)*255/63;c[3]=(v&63)*255/63;}break;default:memcpy(c,p,4);}for(int k=0;k<4;k++)o[k]=c[k];}
static void vert(const U8**pp,int va,V*v){U32 lo=cp[0x50],hi=cp[0x60],A=cp[0x70+va];const U8*p=*pp;U32 ma=cp[0x30],mb=cp[0x40];int pm=ma&63,tm[8];for(int i=0;i<4;i++){tm[i]=(ma>>(6+6*i))&63;tm[i+4]=(mb>>(6*i))&63;}
 if(lo&1)pm=*p++&63;for(int i=0;i<8;i++)if((lo>>(i+1))&1)tm[i]=*p++&63;float P[3]={0,0,0},N[3]={0,0,0},C[2][4]={{255,255,255,255},{255,255,255,255}},T[8][2]={{0}};int d,f;
 if((d=(lo>>9)&3)){int n=2+(A&1);f=(A>>1)&7;const U8*q=attr(&p,d,0,n*fsz[f]);for(int i=0;i<n;i++)P[i]=comp(q,f,i,f<4?(A>>4)&31:0);}
 if((d=(lo>>11)&3)){int nc=(A>>9)&1;f=(A>>10)&7;const U8*q=attr(&p,d,1,(nc&&d==1?9:3)*fsz[f]);if(d>1&&nc&&(A>>31))p+=2*(d-1);for(int i=0;i<3;i++)N[i]=comp(q,f,i,f==1?6:f==3?14:0);}
 for(int j=0;j<2;j++)if((d=(lo>>(13+2*j))&3)){f=(A>>(14+4*j))&7;color(attr(&p,d,2+j,csz[f]),f,C[j]);}
 for(int j=0;j<8;j++)if((d=(hi>>(2*j))&3)){int c,s;tfmt(va,j,&c,&f,&s);const U8*q=attr(&p,d,4+j,(1+c)*fsz[f]);for(int i=0;i<=c;i++)T[j][i]=comp(q,f,i,f<4?s:0);}
 *pp=p;if(!gx_draw)return;float E[3],M[3];for(int i=0;i<3;i++)E[i]=P[0]*xff(((pm+i)*4)&255)+P[1]*xff(((pm+i)*4+1)&255)+P[2]*xff(((pm+i)*4+2)&255)+xff(((pm+i)*4+3)&255);
 int nb=0x400+(pm&31)*3;for(int i=0;i<3;i++)M[i]=N[0]*xff(nb+i*3)+N[1]*xff(nb+i*3+1)+N[2]*xff(nb+i*3+2);float ml=sqrtf(M[0]*M[0]+M[1]*M[1]+M[2]*M[2]);if(ml>0)for(int i=0;i<3;i++)M[i]/=ml;
 float q[6];for(int i=0;i<6;i++)q[i]=xff(0x1020+i);if(xf[0x1026]){v->x=q[0]*E[0]+q[1];v->y=q[2]*E[1]+q[3];v->z=q[4]*E[2]+q[5];v->w=1;}else{v->x=q[0]*E[0]+q[1]*E[2];v->y=q[2]*E[1]+q[3]*E[2];v->z=q[4]*E[2]+q[5];v->w=-E[2];}
 for(int j=0;j<2;j++)for(int k=0;k<4;k++){U32 ct=xf[(k<3?0x100e:0x1010)+j];float mat=(ct&1)?C[j][k]:(xf[0x100c+j]>>(24-8*k))&255,l=255;if(ct&2){l=(ct&64)?C[j][k]:(xf[0x100a+j]>>(24-8*k))&255;U32 lm=((ct>>2)&15)|((ct>>7)&0xf0);
   for(int i=0;i<8;i++)if((lm>>i)&1){int B=0x600+i*16;float L[3],D=0,dd;for(int g=0;g<3;g++){L[g]=xff(B+10+g)-E[g];D+=L[g]*L[g];}dd=sqrtf(D);if(dd>0)for(int g=0;g<3;g++)L[g]/=dd;float df=1,nl=M[0]*L[0]+M[1]*L[1]+M[2]*L[2];int fn=(ct>>7)&3;if(fn==1)df=nl;else if(fn==2)df=nl>0?nl:0;float at=1;if((ct>>9)&1){float cs=1;if((ct>>10)&1){cs=L[0]*xff(B+13)+L[1]*xff(B+14)+L[2]*xff(B+15);if(cs<0)cs=0;float n=xff(B+4)+xff(B+5)*cs+xff(B+6)*cs*cs,de=xff(B+7)+xff(B+8)*dd+xff(B+9)*D;at=de!=0?(n>0?n:0)/de:0;}}l+=((xf[B+3]>>(24-8*k))&255)*df*at;}
   l=l<0?0:l>255?255:l;}v->c[j][k]=mat*l/255;}
 int nt=bp[0]&15;for(int j=0;j<nt&&j<8;j++){U32 g=xf[0x1040+j];int src=(g>>7)&31,ty=(g>>4)&7;float S[4]={0,0,1,1};if(ty>=2){v->t[j][0]=v->c[ty&1][0]/255;v->t[j][1]=v->c[ty&1][1]/255;v->t[j][2]=1;continue;}
  if(src==0)memcpy(S,P,12);else if(src==1)memcpy(S,N,12);else if(src>=5&&src<13){S[0]=T[src-5][0];S[1]=T[src-5][1];}if(!(g&4))S[2]=1;float R[3];for(int i=0;i<3;i++){int m=((tm[j]+i)*4)&255;R[i]=S[0]*xff(m)+S[1]*xff(m+1)+S[2]*xff(m+2)+xff(m+3);}if(!(g&2))R[2]=1;
  if(xf[0x1012]&1){U32 pt=xf[0x1050+j];int m=0x500+(pt&63)*4;if(pt&0x100){float l=sqrtf(R[0]*R[0]+R[1]*R[1]+R[2]*R[2]);if(l>0)for(int i=0;i<3;i++)R[i]/=l;}float Q[3];for(int i=0;i<3;i++)Q[i]=R[0]*xff(m+i*4)+R[1]*xff(m+i*4+1)+R[2]*xff(m+i*4+2)+xff(m+i*4+3);memcpy(R,Q,12);}memcpy(v->t[j],R,12);}
 for(int j=nt;j<8;j++)v->t[j][0]=v->t[j][1]=v->t[j][2]=0;}
static void vsetup(int va){(void)va;}
#ifdef USE_SDL
#include "gxgl.h"
#define XFV xfv++
#else
#define XFV
enum{gl_on=0};static void glprim(int c,int n,const U8*p){}static void glcopy(U32 d,int x,int y,int w,int h){}static void glclear(int x,int y,int w,int h){}static void glskip(U32 a){}
#endif
static void prim(int cmd,int n,const U8*p){static V v[65536];int va=cmd&7;gx_prims++;gx_verts+=n;if(!gx_draw)return;if(gl_on){glprim(cmd,n,p);return;}for(int i=0;i<n;i++)vert(&p,va,v+i);switch(cmd&0xf8){case 0x80:case 0x88:for(int i=0;i+3<n;i+=4){clip(v+i,v+i+1,v+i+2);clip(v+i,v+i+2,v+i+3);}break;case 0x90:for(int i=0;i+2<n;i+=3)clip(v+i,v+i+1,v+i+2);break;case 0x98:for(int i=0;i+2<n;i++)(i&1)?clip(v+i+1,v+i,v+i+2):clip(v+i,v+i+1,v+i+2);break;case 0xa0:for(int i=1;i+1<n;i++)clip(v,v+i,v+i+1);break;}}
void gx_frame_out(U8*rgba,int w,int h,int stride,U32 xfb,U32 pitch,int lines);void gx_frame_skip(U32 xfb);
static void texcopy(U32 d,int x,int y,int w,int h){int half=(d>>9)&1,W2=half?(w+1)/2:w,H2=half?(h+1)/2:h,f=((d>>4)&7)|(((d>>3)&1)<<3),in=(d>>15)&1,zf=(bp[0x43]&7)==3;U32 a=(bp[0x4b]<<5)&0x1ffffff;int k=0;for(;k<nov&&ov[k].a!=a;k++);if(k==64){free(ov[0].px);memmove(ov,ov+1,63*sizeof*ov);k=nov=63;}if(k==nov)nov++;else free(ov[k].px);ov[k].a=a;ov[k].w=W2;ov[k].h=H2;U8*o=ov[k].px=malloc(W2*H2*4);
 for(int j=0;j<H2;j++)for(int i=0;i<W2;i++,o+=4){int sx=x+(half?i*2:i),sy=y+(half?j*2:j);if(sx>=W)sx=W-1;if(sy>=H)sy=H-1;int c[4]={0};if(half){int q=0;for(int n=0;n<4;n++){int X=sx+(n&1),Y=sy+(n>>1);if(X<W&&Y<H){for(int g=0;g<4;g++)c[g]+=efb[Y][X][g];q++;}}for(int g=0;g<4;g++)c[g]/=q;}else for(int g=0;g<4;g++)c[g]=efb[sy][sx][g];
  if(zf){U32 z=zb[sy][sx]*16777215.f;c[0]=z>>16;c[1]=(z>>8)&255;c[2]=z&255;c[3]=255;}if(in){int l=(c[0]*66+c[1]*129+c[2]*25+4224)>>8;if(l>255)l=255;c[0]=c[1]=c[2]=l;if(f<2)c[3]=l;}else switch(f){case 0:case 1:case 8:c[1]=c[2]=c[3]=c[0];break;case 2:case 3:c[1]=c[2]=c[0];break;case 4:c[3]=255;break;case 7:c[0]=c[1]=c[2]=c[3];break;case 9:c[0]=c[2]=c[3]=c[1];break;case 10:c[0]=c[1]=c[3]=c[2];break;}for(int g=0;g<4;g++)o[g]=c[g];}
 for(int i=0;i<ntc;i++)if((tc[i].k3<<5)==a)tc[i].k0=~0u;}
static void bpw(U32 v){U32 r=v>>24,d=v&0xffffff;if(r==0xfe){bpmask=d;return;}d=(bp[r]&~bpmask)|(d&bpmask);if((bp[r]!=d&&r!=0x45&&r!=0x47&&r!=0x48)||r==0x65)dirty=1;bp[r]=d;bpmask=0xffffff;
 if(r==0x45&&(d&2))gx_signal(0,0);else if(r==0x48)gx_signal(1,d&0xffff);else if(r==0x47)gx_signal(2,d&0xffff);
 else if(r>=0xe0&&r<0xe8){int i=(r-0xe0)>>1,k=(d>>23)&1;int(*t)[4]=k?kreg:treg;int a=d&0x7ff,b=(d>>12)&0x7ff;if(k){a&=255;b&=255;}else{if(a&0x400)a-=0x800;if(b&0x400)b-=0x800;}if(r&1){t[i][2]=a;t[i][1]=b;}else{t[i][0]=a;t[i][3]=b;}}
 else if(r==0x65){U32 a=(d&0x3ff)<<9,n=((d>>10)&0x7ff)*32;const U8*p=ramp(bp[0x64]<<5,n);if(p&&0x80000+a+n<=sizeof tmem)memcpy(tmem+0x80000+a,p,n);}
 else if(r==0x52){int x=bp[0x49]&1023,y=(bp[0x49]>>10)&1023,w=(bp[0x4a]&1023)+1,h=((bp[0x4a]>>10)&1023)+1;if(x+w>W)w=W-x;if(y+h>H)h=H-y;if(gl_on){if(gx_draw&&w>0&&h>0){glcopy(d,x,y,w,h);if(d&0x800)glclear(x,y,w,h);}else if(d&0x4000)glskip((bp[0x4b]<<5)&0x1ffffff);if(d&0x4000){gx_copies++;
#ifdef USE_SDL
 gframe++;
#endif
 gx_signal(3,0);}else gx_texcopies++;return;}if(gx_draw)flush();if(!(d&0x4000)&&gx_draw&&w>0&&h>0)texcopy(d,x,y,w,h);if(d&0x4000){gx_copies++;if(gx_draw&&w>0&&h>0)gx_frame_out(&efb[y][x][0],w,h,W*4,(bp[0x4b]<<5)&0x1ffffff,bp[0x4d]<<5,(d&0x400)&&bp[0x4e]?h*256/bp[0x4e]:h);else if(!gx_draw)gx_frame_skip((bp[0x4b]<<5)&0x1ffffff);}else gx_texcopies++;
  if((d&0x800)&&gx_draw){U8 c[4]={bp[0x4f]&255,(bp[0x50]>>8)&255,bp[0x50]&255,(bp[0x4f]>>8)&255};float z=(bp[0x51]&0xffffff)/16777215.f;for(int j=y;j<y+h;j++)for(int i=x;i<x+w;i++){for(int k=0;k<4;k++)if(bp[0x41]&(k<3?8:16))efb[j][i][k]=c[k];if(bp[0x40]&16)zb[j][i]=z;}}
  if(d&0x4000)gx_signal(3,0);}}
static void xfw(U32 a,U32 v){if(a<0x1100&&xf[a]!=v){xf[a]=v;XFV;}if(a==0x1018)cp[0x30]=v;if(a==0x1019)cp[0x40]=v;}
static size_t run(const U8*p,size_t n,int dep){size_t o=0;while(o<n){const U8*q=p+o;size_t l=n-o;U32 c=q[0];size_t k=1;
  if(c==0||c==0x48||c==0x44){}else if(c==0x08){k=6;if(l<k)break;if(cp[q[1]]!=b32(q+2)){cp[q[1]]=b32(q+2);XFV;}}else if(c==0x10){if(l<5)break;U32 h=b32(q+1),m=((h>>16)&15)+1;k=5+4*m;if(l<k)break;for(U32 i=0;i<m;i++)xfw((h&0xffff)+i,b32(q+5+4*i));}
  else if(c==0x20||c==0x28||c==0x30||c==0x38){k=5;if(l<k)break;int ar=12+((c-0x20)>>3);U32 ix=b16(q+1),h=b16(q+3),m=(h>>12)+1;const U8*s=ramp(cp[0xa0+ar]+ix*(cp[0xb0+ar]&255),4*m);if(s)for(U32 i=0;i<m;i++)xfw((h&0xfff)+i,b32(s+4*i));}
  else if(c==0x40){k=9;if(l<k)break;U32 z=b32(q+5);const U8*s=ramp(b32(q+1),z);if(s&&dep<2)run(s,z,dep+1);}else if(c==0x61){k=5;if(l<k)break;bpw(b32(q+1));}
  else if(c>=0x80&&c<0xc0){if(l<3)break;int cnt=b16(q+1);k=3+(size_t)cnt*vsize(c&7);if(l<k)break;prim(c,cnt,q+3);}else{gx_bad++;}
  o+=k;}return o;}
static U8 q[1<<24];static size_t qn,need;
void gx_write(uint64_t v,int s){for(int i=s-1;i>=0;i--)q[qn++]=v>>(8*i);if(qn<need&&qn<sizeof q-64)return;size_t u=run(q,qn,0);if(u){memmove(q,q+u,qn-u);qn-=u;}need=0;if(qn>=3&&q[0]>=0x80&&q[0]<0xc0)need=3+(size_t)b16(q+1)*vsize(q[0]&7);if(qn>=sizeof q-64)qn=0;}
void gx_writebuf(const U8*b,int n){memcpy(q+qn,b,n);qn+=n;if(qn<need&&qn<sizeof q-64)return;size_t u=run(q,qn,0);if(u){memmove(q,q+u,qn-u);qn-=u;}need=0;if(qn>=3&&q[0]>=0x80&&q[0]<0xc0)need=3+(size_t)b16(q+1)*vsize(q[0]&7);if(qn>=sizeof q-64)qn=0;}
