#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stub/hw.h"
#define LOAD_BE32(p) __builtin_bswap32(*(const u32 *)(p))
u8 demo_dac[768]; u32 part_work[128*1024/4];
static u8 bufs[2][64000]; static int back; u8 *host_back = bufs[0]; static int pending;
void video_flip_request(void){ pending=1; }
void video_flip_wait(void){ if(pending){ back^=1; host_back=bufs[back]; pending=0; } }
void video_flip(void){ video_flip_request(); video_flip_wait(); }
static u8 bkg[768+64000], mie[768+400*34]; static u16 wat[3][14000];
const u8 *demo_data(u32 i, u32 *sz){ (void)sz; if(i==14) return bkg; if(i==15) return mie; return (const u8*)wat[i-16]; }
void demo_draw_picture(const u8 *p){ memcpy(host_back,p,64000); }
static long fr;
int demo_musplus(void){ return 0; }
u32 demo_mus_pos(void){ return (u32)((fr/40)<<8 | (fr%40)); }
int demo_musplus_reached(int *a,int lo){ (void)a;(void)lo; return fr > 9000; }
#include "ray.c"
#include "split.c"
static long nsplit[4];
static int dk; static u32 da, dseq; static const void *db;
void host_post(u32 kind, u32 a, const void *b, u32 seq){
  if(dk){ int k=dk; dk=0; rayscrl_slave(k,da,db,dseq); }
  if(rand()%4==0){ dk=kind; da=a; db=b; dseq=seq; nsplit[3]++; return; }
  u32 n=SPLIT_NUM(split_hi); u32 r=rand()%(n+2); split_lo=SPLIT_TAG(split_lo)|r; nsplit[r==0?0:r>n?2:1]++;
  rayscrl_slave(kind,a,b,seq);
}
/* reference: the original's page, putrouts1 (ROUTINES.ASM:202-230) and the
 * move (DEMO.PAS:183-185) */
static u8 page[64000], rfb[158*34+1]; static int rinit, rscp; static long nscr;
static void ref_hook(void){
  if(!rinit){ memcpy(page,bg,64000); memset(rfb,0,sizeof rfb); rscp=0; rinit=1; }
  if(phase>=3 && nscr>=0 && rscp<0) {}
  const u16*p=wat[sss];
  for(int f=0;f<158*34;f++){ u16 c=*p++; while(c--){ u16 di=*p++; page[di]= rfb[f]?rfb[f]:bg[di]; } }
  if(phase>=3 && sss==2){ memmove(rfb,rfb+1,158*34); for(int x=0;x<34;x++) rfb[158+x*158]=mfont[x*400+rscp]; if(rscp<390) rscp++; }
  nscr++;
}
static int cmpz(void){ for(int i=0;i<64000;i++){ u8 a=host_back[i], b=page[i]; if(a!=b && !(b==0&&a==181)) return 1; } return 0; }
static u8 *rd(const char*n,long off,long len,u8*d){FILE*f=fopen(n,"rb");fseek(f,off,0);fread(d,1,len,f);fclose(f);return d;}
int main(int argc,char**argv){
  rd("BKG.CLX",10,768,bkg); rd("BKG.CLX",778,64000,bkg+768);
  rd("MIEKKA.SCI",10,768,mie); rd("MIEKKA.SCI",778,400*34,mie+768);
  const char*pn[3]={"WAT1.DAT","WAT2.DAT","WAT3.DAT"};
  for(int k=0;k<3;k++){FILE*f=fopen(pn[k],"rb"); fread(wat[k],2,14000,f); fclose(f);}
  rayscrl_init(); if(argc>1){ wl[0].max=wl[1].max=atoi(argv[1]); }
  srand(3); int bad=0, done=0;
  for(fr=0; fr<30000 && !bad && !done; fr++){
    int st=1+(rand()%6==0);
    done=rayscrl_frame(st);
    if(rinit && cmpz()){ int d=0; for(int i=0;i<64000;i++) d+=host_back[i]!=page[i] && !(page[i]==0&&host_back[i]==181); printf("mismatch frame %ld (%d px) phase %d\n",fr,d,phase); bad=1; }
  }
  printf("splits all/mid/none/late %ld %ld %ld %ld, frames %ld scr %ld done %d scp %d ok=%d\n",nsplit[0],nsplit[1],nsplit[2],nsplit[3],fr,nscr,done,scp,!bad);
  return bad;
}
