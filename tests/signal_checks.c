#include "mixer_model.h"
#include <assert.h>
#include <stdio.h>

// Six orthogonal probes let us recover every contribution at each output.
// These buffers are never passed to Core Audio.
static double probe(int id,int frame){
 return __builtin_parity((unsigned)((id+1)&frame))?-0.0625:0.0625;
}
static double scale(int16_t g){return g==INT16_MIN?0:pow(10.,g/5120.);}
static void checkSignal(const MixerSession *m){
 double contribution[4][6]={{0}};
 for(int frame=0;frame<64;frame++){
  for(int bus=0;bus<4;bus++){
   double out=0;
   for(int s=0;s<6;s++)
    out+=probe(m->device.usb.route[s],frame)*scale(m->device.dsp[6*bus+s]);
   assert(fabs(out)<1);
   for(int id=0;id<6;id++)contribution[bus][id]+=out*probe(id,frame)*4.;
  }
 }
 for(int b=0;b<4;b++)for(int id=0;id<6;id++){
  double expected=(id%2==b%2)?1:0;
  if(id>=4){
   int p=b/2,i=id-4;
   double g=scale(m->settings.level[p][i]);
   expected=(m->settings.enabled[p]&(1<<i))?
    (m->settings.link?expected*g:g*pow(10.,-6.0234375/20.)):0;
  }
  assert(fabs(contribution[b][id]-expected)<1e-11);
 }
}
int main(void){
 const int16_t orders[][6]={{0,1,2,3,4,5},{4,5,0,1,2,3},{5,1,0,4,3,2}};
 unsigned cases=0;
 for(int o=0;o<3;o++){
  MixerSession start;
  assert(modelDemo(&start,orders[o]));
  checkSignal(&start);
  for(int a=0;a<32;a++){
   MixerSession saved=start;
   DirectSettings x=start.settings;
   x.link=a&1;x.enabled[0]=(a>>1)&3;x.enabled[1]=a>>3;
   x.level[0][0]=-256;x.level[0][1]=-768;x.level[1][0]=-1536;x.level[1][1]=-3072;
   assert(modelApply(&saved,x,0));
   checkSignal(&saved);
   for(int b=0;b<32;b++){
    MixerSession m=saved;
    DirectSettings y=x;
    y.link=b&1;y.enabled[0]=(b>>1)&3;y.enabled[1]=b>>3;
    assert(modelApply(&m,y,0));
    checkSignal(&m);
    assert(modelRestore(&m,&saved));checkSignal(&m);
    assert(!memcmp(saved.device.dsp,m.device.dsp,sizeof m.device.dsp));
    m.device.generation++;
    VirtualMixer untouched=m.device;
    assert(!modelApply(&m,y,0)&&!modelRestore(&m,&saved));
    assert(!memcmp(&untouched,&m.device,sizeof untouched));
    cases++;
   }
  }
 }
 printf("%u transitions, signal restores and reconnect blocks OK\n",cases);
}
