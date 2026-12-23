/* Sound chip model: runs the game's audio command lists. Original code. */
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
typedef uint8_t U8;typedef uint16_t U16;typedef int16_t S16;typedef uint32_t U32;typedef int32_t S32;
extern U8*gx_ram;extern U32 gx_ram_size;U8*snd_aram;unsigned long snd_lists,snd_voices,snd_unknown;
enum{N=160};static S32 B[9][N];/* main L R S, aux A L R S, aux B L R S */
static U8 dummy[4096];
static U8*mp(U32 a,U32 n){a&=0x3fffffff;return a+n<=gx_ram_size?gx_ram+a:dummy;}
static U32 g16(const U8*p){return p[0]<<8|p[1];}static S32 g32(const U8*p){return (S32)((U32)p[0]<<24|p[1]<<16|p[2]<<8|p[3]);}
static void p16(U8*p,U32 v){p[0]=v>>8;p[1]=v;}static void p32(U8*p,U32 v){p[0]=v>>24;p[1]=v>>16;p[2]=v>>8;p[3]=v;}
static S32 cl(S32 v){return v<-32768?-32768:v>32767?32767:v;}
enum{NEXT=0,SRC=4,CTL=6,STATE=7,STREAM=8,MIX=9,UPN=34,UPD=39,DPOP=41,VOL=50,LOOPF=55,FMT=56,LOOPA=57,ENDA=59,CURA=61,COEF=63,GAIN=79,PS=80,Y1=81,Y2=82,RATIO=83,FRAC=85,LAST=86,LPS=90,LY1=91,LY2=92,WORDS=93};
static U16 pb[WORDS];
#define A32(i) ((U32)pb[i]<<16|pb[(i)+1])
#define S32W(i,v) (pb[i]=(v)>>16,pb[(i)+1]=(v))
static U8 ar(U32 a){return snd_aram[a&0xffffff];}
static S32 fetch(void){if(pb[STATE]!=1)return 0;U32 cur=A32(CURA)&0x3fffffff,end=A32(ENDA)&0x3fffffff;S32 v=0;
 switch(pb[FMT]){case 0x0a:{U32 a=cur*2;v=(S16)(ar(a)<<8|ar(a+1));v=cl((v*(S32)(S16)pb[GAIN])>>11);break;}case 0x19:v=cl(((S32)(int8_t)ar(cur)*(S32)(S16)pb[GAIN])>>3);break;
 default:{if((cur&15)==0){pb[PS]=ar(cur>>1);cur+=2;}int ps=pb[PS],n=ar(cur>>1);n=(cur&1)?n&15:n>>4;if(n>7)n-=16;int k=(ps>>4)&7;long long t=((long long)n<<((ps&15)+11))+(long long)(S16)pb[COEF+2*k]*(S16)pb[Y1]+(long long)(S16)pb[COEF+2*k+1]*(S16)pb[Y2]+0x400;v=cl((S32)(t>>11));}}
 if(pb[FMT]==0||pb[FMT]==0x0a||pb[FMT]==0x19){pb[Y2]=pb[Y1];pb[Y1]=v;}
 if(cur>=end){if(pb[LOOPF]){cur=A32(LOOPA)&0x3fffffff;pb[PS]=pb[LPS];if(pb[STREAM]!=1){pb[Y1]=pb[LY1];pb[Y2]=pb[LY2];}}else{pb[STATE]=0;cur++;}}else cur++;S32W(CURA,cur);return v;}
static void voice(void){for(int ms=0,uo=0;ms<5;ms++){const U8*u=mp(A32(UPD),1024);for(int i=0;i<pb[UPN+ms]&&uo<250;i++,uo++){U32 o=g16(u+uo*4),v=g16(u+uo*4+2);if(o<WORDS)pb[o]=v;}
  if(pb[STATE]!=1)continue;S32 s[32];int m=pb[SRC];U32 ratio=A32(RATIO),fr=pb[FRAC];S32 L[4];for(int i=0;i<4;i++)L[i]=(S16)pb[LAST+i];
  for(int i=0;i<32;i++){if(m==2){s[i]=fetch();continue;}fr+=ratio;U32 adv=fr>>16;fr&=0xffff;if(adv>64)adv=64;while(adv--){L[0]=L[1];L[1]=L[2];L[2]=L[3];L[3]=fetch();}
   /* cubic interpolation close to the chip's 4-point filter */ if(m==1)s[i]=L[2]+(S32)(((long long)(L[3]-L[2])*(int)fr)>>16);else{float t=fr/65536.f,a=L[0],b=L[1],c=L[2],d=L[3];s[i]=cl((S32)(b+.5f*t*(c-a+t*(2*a-5*b+4*c-d+t*(3*(b-c)+d-a)))));}}
  if(m!=2){pb[FRAC]=fr;for(int i=0;i<4;i++)pb[LAST+i]=L[i];}
  {U32 v=pb[VOL];S32 d=(S16)pb[VOL+1];for(int i=0;i<32;i++){s[i]=(S32)(((long long)s[i]*v)>>15);v=(v+d)&0xffff;}pb[VOL]=v;}
  U32 c=pb[CTL];int on[9]={1,1,(c&4)!=0,c&1,c&1,(c&1)&&(c&4),(c&2)!=0,(c&2)!=0,(c&2)&&((c&4)||(c&16))},rp=(c&8)!=0;/* order inside the record: L R, AuxA L R, AuxB L R, AuxB S, S, AuxA S */
  static const U8 at[9]={0,1,7,2,3,8,4,5,6};static const U8 dp[9]={0,3,6,1,4,7,2,5,8};
  for(int b=0;b<9;b++)if(on[b]){int w=MIX+at[b]*2;U32 v=pb[w];S32 d=rp?(S16)pb[w+1]:0,x=0;S32*o=B[b]+ms*32;for(int i=0;i<32;i++){x=(S32)(((long long)s[i]*v)>>15);o[i]+=x;v=(v+d)&0xffff;}if(rp)pb[w]=v;pb[DPOP+dp[b]]=x;}}}
static void get(U32 a,int*b,int n,int add,int neg){const U8*p=mp(a,n*N*4);for(int k=0;k<n;k++)for(int i=0;i<N;i++){S32 v=g32(p+(k*N+i)*4);if(neg)v=-v;B[b[k]][i]=add?B[b[k]][i]+v:v;}}
static void put(U32 a,int b,int n){if(!a)return;U8*p=mp(a,n*N*4);if(p==dummy)return;for(int k=0;k<n;k++)for(int i=0;i<N;i++)p32(p+(k*N+i)*4,B[b+k][i]);}
void snd_list(U32 a){snd_lists++;const U8*p=mp(a,2048),*e=p+2040;int more=0;
 #define ARG ({U32 v_=g16(p);p+=2;v_;})
 #define ADR ({U32 h_=ARG;h_<<16|ARG;})
 while(p<e){U32 op=ARG;switch(op){
  case 0:{const U8*q=mp(ADR,54);for(int b=0;b<9;b++){S32 v=g32(q+b*6),d=(S16)g16(q+b*6+4);for(int i=0;i<N;i++){B[b][i]=v;if(v)v+=d;}}break;}
  case 1:{const U8*q=mp(ADR,3*N*4);U32 v[3];for(int i=0;i<3;i++)v[i]=ARG;for(int g=0;g<3;g++)if(v[g])for(int k=0;k<3;k++)for(int i=0;i<N;i++)B[g*3+k][i]+=(S32)(((long long)g32(q+(k*N+i)*4)*v[g])>>15);break;}
  case 2:{static U32 cur;cur=ADR;if(p+2<=e&&g16(p)==3){p+=2;}int n=0;for(U32 v=cur;v&&n<128;n++){U8*q=mp(v,WORDS*2);if(q==dummy)break;for(int i=0;i<WORDS;i++)pb[i]=g16(q+2*i);U32 nx=A32(NEXT);voice();snd_voices++;for(int i=0;i<WORDS;i++)p16(q+2*i,pb[i]);v=nx;}break;}
  case 3:break;
  case 4:case 5:{U32 w=ADR,r=ADR;int b=op==4?3:6;put(w,b,3);int m[3]={0,1,2};if(r)get(r,m,3,1,0);break;}
  case 6:put(ADR,0,3);break;
  case 7:{U32 s=ADR;int l=0,r=1;get(s,&l,1,0,0);get(s,&r,1,0,0);memset(B[2],0,sizeof B[2]);break;}
  case 9:{U32 r=ADR;int m[3]={0,1,2};get(r,m,3,1,0);break;}
  case 8:p+=20;break;case 10:p+=8;break;case 11:p+=4;break;case 12:p+=4;break;
  case 13:{U32 n=ADR;(void)ARG;if(++more>8)return;p=mp(n,2048);e=p+2040;break;}
  case 14:{U32 su=ADR,lr=ADR;U8*q=mp(su,N*2);if(su&&q!=dummy)for(int i=0;i<N;i++)p16(q+2*i,cl(B[2][i]));q=mp(lr,N*4);if(q!=dummy)for(int i=0;i<N;i++){p16(q+4*i,cl(B[1][i]));p16(q+4*i+2,cl(B[0][i]));}break;}
  case 15:return;
  case 16:{U32 w=ADR,r=ADR;put(w,6,2);const U8*q=mp(r,2*N*4);for(int k=0;k<2;k++)for(int i=0;i<N;i++){S32 v=g32(q+(k*N+i)*4);B[6+k][i]=v;B[k][i]+=v;}break;}
  case 17:{U32 s=ADR;int l=0,r=1;get(s,&l,1,0,1);get(s,&r,1,0,0);memset(B[2],0,sizeof B[2]);break;}
  case 18:{U32 w=ADR,w2=ADR,r0=ADR,r1=ADR,r2=ADR;put(w,3,3);put(w2,6,3);int m=0;get(r0,&m,1,1,0);m=1;get(r1,&m,1,1,0);m=2;get(r2,&m,1,1,0);break;}
  default:snd_unknown++;return;}}}
