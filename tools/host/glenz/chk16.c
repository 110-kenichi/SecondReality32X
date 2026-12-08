#include "orig.h"
int main(void)
{
    o_load(); o_bounce(); o_start();
    long mx = 0, mxj=0, mxya=0;
    for (int f = 1; f <= 800; f++) {
        long p = (long)o_yposa * o_boingm; if (labs(p) > mx) mx = labs(p);
        if (labs(o_yposa) > mxya) mxya = labs(o_yposa);
        if (labs(o_jello)>mxj) mxj=labs(o_jello);
        o_step();
    }
    printf("max |yposa*boingm| before %ld, yposa %ld jello %ld\n", mx, mxya, mxj);
    /* bounce iterations */
    int yy=0,ya=0,n=0; for(;;){ya++;yy+=ya;if(yy>768){yy-=ya;ya=-ya*2/3;if(ya>-4&&ya<4)break;} n++;} printf("bounce iterations drawn %d\n", n);
    int zy=0,zya=0,k=0; while(zy!=260){zya++;zy+=zya/4;if(zy>260)zy=260;k++;} printf("zoomer steps %d\n",k);
}
