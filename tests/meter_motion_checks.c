#include <assert.h>
#include <stdio.h>
#include "meter_motion.h"
int main(void){
 for(int from=-96;from<=0;from++)for(int to=-96;to<=0;to++){
  MeterMotion m=meterTransition(from,to,10);
  double prev=meterAt(&m,10);
  assert(prev==meterPosition(fmax(from,to)));
  for(int ms=1;ms<=200;ms++){
   double v=meterAt(&m,10+ms*.001);
   assert(v>=-60 && v<=0 && (to>=from?v>=prev:v<=prev));
   prev=v;
  }
  assert(prev==meterPosition(to));
  MeterMotion changed=meterTransition(meterAt(&m,10.04),-15,10.04);
  assert(meterAt(&changed,10.04)==fmax(-15,meterAt(&m,10.04)));
 }
 MeterMotion silence=meterTransition(-96,-72,0);
 assert(!silence.duration);
 for(int up=0;up<=1;up++){
  MeterMotion m=meterTransition(up?-96:0,up?0:-96,0);
  for(int i=0;i<=12;i++)printf("%.1f ",meterAt(&m,i/60.));
  puts("");
 }
}
