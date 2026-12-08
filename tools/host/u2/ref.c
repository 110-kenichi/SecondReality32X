#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char u8; typedef unsigned short u16; typedef short s16; typedef unsigned int u32; typedef int s32;
#define HOTIN static inline
#define UNIT_SH 2
#define UNIT_ROWS 4
#define UNITS 50
#define NOLINK 0xFFFF
#define R_HEAD 6
typedef struct { u16 *l0; u16 head[UNITS]; void *uw; } vctx;
static vctx *ctx[2];
static u8 FB[320*200]; volatile u8 *visu_fb=FB;
static u16 afd_[512];
#include "oldsec.c"
#include "gen.h"
static u16 L[400000]; static int lp; static u16 tail[UNITS]; static vctx c0;
static void add(int n, s16 *X, s16 *Y, u16 *GR, int grd, u8 col){
  int bx=0; s16 dx=Y[0],bp=dx; for(int i=1;i<n;i++){ if(Y[i]>bp)bp=Y[i]; if(Y[i]<dx){dx=Y[i];bx=i;} }
  if(dx==bp) return;
  int u0=dx>>UNIT_SH,u1=(bp-1)>>UNIT_SH;
  u16*r=L+lp; int off=lp;
  r[0]=n;r[1]=col;r[2]=grd;r[3]=bx;r[4]=dx;r[5]=bp;
  u16*q=r+R_HEAD;
  for(int u=u0;u<=u1;u++){ *q++=NOLINK; if(c0.head[u]==NOLINK) c0.head[u]=off; else { u16*t=L+tail[u]; t[R_HEAD+u-((s16)t[4]>>UNIT_SH)]=off; } tail[u]=off; }
  for(int i=0;i<n;i++) q[i]=X[i]; q+=n; for(int i=0;i<n;i++) q[i]=Y[i]; q+=n;
  if(grd){ for(int i=0;i<n;i++) q[i]=GR[i]; q+=n; }
  u16*sg=q+2*n;
  for(int k=0;k<n;k++){ int j=k+1==n?0:k+1; s16 yk=Y[k],yj=Y[j]; int up=k,lo=j; if(yj<yk){up=j;lo=k;}
    s16 h=yk>yj?yk-yj:yj-yk; s32 sl=0; s16 g=0;
    if(h){ sl=(s32)(((u32)(s16)X[lo]-(u32)(s16)X[up])<<16)/(s32)h; if(grd) g=(s16)((s16)(GR[lo]-GR[up])/h);}
    q[2*k]=(u16)((u32)sl>>16); q[2*k+1]=(u16)sl; if(grd) sg[k]=g; }
  lp = (sg + (grd?n:0)) - L;
}
static u8 BG[64000];
int main(int argc,char**argv){
  load_afd(afd_); afd=afd_;
  static unit_work uw; c0.l0=L; c0.uw=&uw; ctx[0]=&c0;
  int T=atoi(argv[1]); FILE*o=fopen(argv[2],"wb");
  for(int t=0;t<T;t++){
    lp=0; for(int u=0;u<UNITS;u++) c0.head[u]=NOLINK;
    scene(t, add);
    for(int k=0;k<64000;k++) BG[k]=(u8)(k*7+t);
    job_bg = (t&1)?BG:0; job_clear = (t&1)?0:256;
    memset(FB,0x55,64000);
    for(int u=0;u<UNITS;u++){ int b0=u*4; for(int r=0;r<4;r++) gaps_row(FB+(b0+r)*320,b0+r,0);
      for(u32 o2=c0.head[u];o2!=NOLINK;){ const u16*r=L+o2; fill_poly(r,b0,b0+4,0); o2=r[R_HEAD+u-((s16)r[4]>>UNIT_SH)]; } }
    fwrite(FB,1,64000,o);
  }
  fclose(o);
}
