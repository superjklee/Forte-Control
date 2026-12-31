#include <assert.h>
#include <stdio.h>
#include "direct71.h"
typedef struct {Matrix m;int writes,fail,rising,bad;} Mock;
static int transfer(void *p,int op,int n,int16_t *v){
 Mock *t=p;
 if(!op){*v=t->m.route[n];return 0;}
 assert(n>=16&&n<=23);
 int16_t *a=&t->m.gain[n/4][n%4];
 if(op==1){*v=*a;return 0;}
 assert(op==2&&(*v==INT16_MIN||*v==-1542||!*v));
 if(++t->writes==t->fail)return -1;
 if(*v>*a)t->rising=1;
 if(*v<*a)assert(!t->rising);
 if(!t->bad)*a=*v;
 return 0;
}
int main(void){
 for(int i=0;i<8;i++)for(int j=0;j<8;j++){
  Mock t={.m=d71Matrix(i)};
  assert(d71Decode(&t.m)==((i&3)?i:D71Blank));
  assert(d71Change(transfer,&t,i,j));
  for(int s=4;s<=5;s++)for(int b=0;b<4;b++)
   assert(t.m.gain[s][b]==(!(j&(1<<(s-4)))?INT16_MIN:j&4?(b%2==s-4?0:INT16_MIN):-1542));
  for(int k=1;k<=t.writes;k++){
   Mock bad={.m=d71Matrix(i),.fail=k};
   assert(!d71Change(transfer,&bad,i,j)&&bad.writes==k);
  }
 }
 Mock t={.m=d71Matrix(0)};
 assert(!d71Change(transfer,&t,D71Blank,3)&&!t.writes);
 assert(d71Change(transfer,&t,D71Blank,0)&&t.writes==8);
 t=(Mock){.m=d71Matrix(3),.bad=1};
 assert(!d71Change(transfer,&t,3,7)&&t.writes==1);
 t=(Mock){.m=d71Matrix(3)};
 t.m.gain[5][3]=-512;
 assert(d71Decode(&t.m)==-1&&!d71Change(transfer,&t,3,7)&&!t.writes);
 t.m=d71Matrix(3);t.m.route[4]=0;
 assert(!d71Change(transfer,&t,3,7)&&!t.writes);
 puts("64 transitions, all write cutoffs, stale read, route, blank OK");
}
