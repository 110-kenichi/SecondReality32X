#include <stdio.h>
#include <stdint.h>
int main(void){
 for(int mode=0;mode<2;mode++){
  int ypos=-9000,yposa=0,m=6,d=7;
  for(int f=1;f<710;f++){
    yposa+=31; ypos+=yposa/40;
    if(ypos>-300){ ypos-=yposa/40;
      int p = -yposa*m; int p16=(int16_t)p;
      printf("%s f%d yposa %d m%d d%d p %d p16 %d\n", mode?"16":"32", f, yposa, m, d, p, p16);
      yposa = (mode? p16 : p)/d; m+=2; d++; }
  }
 }
}
