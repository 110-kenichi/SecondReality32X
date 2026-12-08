#ifndef AFILLDIV   /* run.sh: -DAFILLDIV=\"$R/assets/visu/AFILLDIV.INC\" */
#define AFILLDIV "../../../assets/visu/AFILLDIV.INC"
#endif
/* random scenes (own LCG: the same in both programs) */
static unsigned g_seed;
static int rnd(void){ g_seed = g_seed*1103515245u+12345u; return (g_seed>>8)&0x7fffff; }
typedef void (*addfn)(int n, s16 *X, s16 *Y, u16 *GR, int grd, u8 col);
static void scene(int t, addfn add){
  g_seed = 1234567u + t*7919u;
  int np = 1+rnd()%(t%10==0?400:60);
  for(int p=0;p<np;p++){
    int n=3+rnd()%6; s16 X[16],Y[16]; u16 G[16];
    int cx=rnd()%360-20, cy=rnd()%240-20, rx=1+rnd()%(t%3?60:250), ry=1+rnd()%(t%3?40:150);
    double a0=(rnd()%1000)/1000.0*6.283;
    for(int k=0;k<n;k++){ double a=a0+6.283*k/n; int x=cx+(int)(rx*__builtin_cos(a)), y=cy+(int)(ry*__builtin_sin(a));
      if(x<0)x=0; if(x>319)x=319; if(y<0)y=0; if(y>199)y=199; X[k]=x; Y[k]=y; G[k]=(rnd()%30+1)<<8; }
    /* sometimes a non-convex one (turns upwards) */
    if (rnd()%20==0 && n>4) { Y[2]=Y[0]; Y[3]=(Y[3]+199)/2; }
    add(n,X,Y,G,rnd()&1,rnd()%250+1);
  }
}
static void load_afd(u16 *a){
  FILE*f=fopen(AFILLDIV,"r"); int i=0; char line[4096];
  while(fgets(line,sizeof line,f)){ char*p=line; while((p=strpbrk(p,"-0123456789"))){ long v=strtol(p,&p,0); if(i<512) a[i++]=(u16)v; } }
  fclose(f);
}
