#include <assert.h>
#include <stdio.h>
#include "mix72.h"
// Independent reference in the original normalized fader coordinates.
static double referenceLoss(double x){
 double a=1./361.;
 double db=134.-134.*(pow(a,x)-1.)/(a-1.);
 double distance=fabs(2*x-1.);
 if(distance<.25)db-=(6.7-1542./256.)*pow(cos(distance*2*M_PI),2);
 return db;
}
int main(void){
 int16_t last[2]={0,INT16_MIN};
 for(int n=-10000;n<=10000;n++){
  double pos=n/10000.;
  int16_t g[2],mirror[2];
  inputPanGains(g,0,pos);inputPanGains(mirror,0,-pos);
  assert(g[0]==mirror[1]&&g[1]==mirror[0]);
  assert(g[0]<=last[0]&&g[1]>=last[1]);
  for(int side=0;side<2;side++){
   double loss=referenceLoss((1.+(side?pos:-pos))*.5);
   assert(fabs(g[side]+fmin(32768.,loss*256.))<=.500001);
   last[side]=g[side];
  }
  if(n>=0&&n%2500==0)printf("%d%% %.6f %.6f\n",n/100,g[0]/256.,g[1]/256.);
 }
 puts("20001 reference positions, symmetry and monotonicity OK");
 for(int level=0;level>=-96*256;level-=256)for(int pos=-100;pos<=100;pos++){
  int16_t g[2];double pan;
  inputPanGains(g,level,pos/100.);
  if(!pos)assert(g[0]==level-1542&&g[1]==level-1542);
  if(pos==100||pos==-100)assert(g[pos>0]==level&&g[pos<0]==INT16_MIN);
  int back=inputFader(g,&pan);
  if(g[0]==INT16_MIN||g[1]==INT16_MIN){
   // The quieter side may fall below the hardware floor.
   assert(back==g[pos>0]&&pan==(pos>0?1:-1));
   assert(level-256*referenceLoss((100-fabs((double)pos))/200.)<=INT16_MIN+.5);
  }else assert(fabs((double)back-level)<=1&&fabs(pan-pos/100.)<.001);
 }
 int16_t silent[2];double p0;
 inputPanGains(silent,INT16_MIN,0);
 assert(inputFader(silent,&p0)==INT16_MIN);
 MixState partial={.base=d71Matrix(3)};
 inputPanGains(partial.base.gain[4],-3072,.5);
 mix72Link(&partial,3,7);
 assert(partial.base.gain[4][0]==-3072&&partial.base.gain[4][1]==INT16_MIN);
 mix72Link(&partial,7,3);
 assert(partial.base.gain[4][0]==-4614&&partial.base.gain[4][1]==-4614);
 puts("19497 input level/pan cases, silence and intermediate Link OK");
 for(int mask=0;mask<4;mask++){
  MixState m={.base=d71Matrix(3)};
  for(int s=0;s<4;s++)for(int b=0;b<4;b++)m.base.gain[s][b]=s%2==b%2?0:INT16_MIN;
  assert(mix72Valid(&m.base)&&mix72HasDAW(&m.base));
  Matrix old=m.base;
  mix72Link(&m,mask,mask|4);
  Matrix active=mix72Signal(&m,mask|4);
  assert(mix72Mode(&active)==(mask?mask|4:0));
  mix72Link(&m,mask|4,mask);assert(!memcmp(&old,&m.base,sizeof old));
  for(int p=0;p<2;p++)for(int j=0;j<64;j++)for(int k=0;k<64;k++){
   m.mute[p]=j;m.solo[p]=k;
   Matrix v=mix72Signal(&m,mask);
   for(int i=0;i<6;i++)for(int b=0;b<4;b++){
    int off=(i>=4&&!(mask&(1<<(i-4))))||(b/2==p&&((k?~k:j)&(1<<i)));
    assert(v.gain[i][b]==(off?INT16_MIN:m.base.gain[i][b]));
   }
   m.mute[p]=m.solo[p]=0;
  }
 }
 puts("32768 mute/solo/direct cases and Link round trips OK");
}
