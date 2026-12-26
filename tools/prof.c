#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned c[0x4000000];           /* per word, 0 .. 0x07FFFFFF and 0x20000000 .. */
int main(void){char l[400];while(fgets(l,400,stdin)){char*p=strchr(l,'[');if(!p)continue;p=strchr(p,'/');if(!p)continue;unsigned a=strtoul(p+1,0,16);
 if(a>=0x20000000&&a<0x24000000)a=a-0x20000000+0x4000000; if(a<0x8000000)c[a>>1]++;}
 for(unsigned i=0;i<0x4000000;i++)if(c[i]){unsigned a=i*2;if(a>=0x4000000)a=a-0x4000000+0x20000000;printf("%x %u\n",a,c[i]);}return 0;}
