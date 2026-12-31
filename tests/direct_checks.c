#include <assert.h>
#include <stdio.h>
#include "mixer_model.h"
static int count;
static void test(const int16_t ids[6]){
 MixerSession first;
 assert(modelDemo(&first,ids));
 for(int s=0;s<6;s++)for(int b=0;b<4;b++)assert(first.device.usb.gain[s][b]==INT16_MIN);
 for(int bits=0;bits<32;bits++){
  MixerSession m=first;
  DirectSettings x=m.settings;
  x.link=bits&1;x.enabled[0]=(bits>>1)&3;x.enabled[1]=bits>>3;
  assert(modelApply(&m,x,0));
  bool rising=false;
  for(unsigned k=0;k<m.last.count;k++){
   DirectStep t=m.last.step[k];
   assert(ids[t.cell/4]>=4);
   if(t.after>t.before)rising=true;
   else assert(!rising);
  }
  for(int b=0;b<4;b++)for(int s=0;s<6;s++){
   int id=ids[s];
   int expected=id%2==b%2?0:INT16_MIN;
   if(id>=4){
    if(!(x.enabled[b/2]&(1<<(id-4))))expected=INT16_MIN;
    else if(!x.link)expected=-1542;
   }else assert(m.device.usb.gain[s][b]==INT16_MIN);
   assert(m.device.dsp[6*b+s]==expected);
  }
  assert(modelApply(&m,first.settings,0));
  assert(!memcmp(m.device.dsp,first.device.dsp,sizeof m.device.dsp));
  count++;
 }
}
static void permutations(int16_t a[6],int i){
 if(i==6){test(a);return;}
 for(int j=i;j<6;j++){
  int t=a[i];a[i]=a[j];a[j]=t;
  permutations(a,i+1);
  t=a[i];a[i]=a[j];a[j]=t;
 }
}
int main(void){
 int16_t ids[6]={0,1,2,3,4,5};
 permutations(ids,0);
 assert(count==23040);
 MixerSession first,m;
 assert(modelDemo(&first,ids));
 DirectSettings x=first.settings;x.link=false;
 for(unsigned k=1;k<=8;k++){
  m=first;
  assert(!modelApply(&m,x,k)&&m.locked&&m.attempted==k);
  DirectStep t=m.last.step[k-1];
  assert(m.device.usb.gain[t.cell/4][t.cell%4]==t.after);
  assert(m.device.dsp[(t.cell%4)*6+t.cell/4]==t.before);
  VirtualMixer before=m.device;
  assert(!modelApply(&m,x,0)&&!memcmp(&before,&m.device,sizeof before));
  assert(modelRestore(&m,&first)&&!m.locked&&modelMatches(&m));
  assert(!memcmp(m.device.dsp,first.device.dsp,sizeof m.device.dsp));
  assert(m.attempted==k-1);
  assert(modelApply(&m,x,0));
  assert(!modelRecover(&m,&first,k)&&m.locked&&m.attempted==k);
  assert(modelRestore(&m,&first)&&!memcmp(m.device.dsp,first.device.dsp,sizeof m.device.dsp));
 }
 MonitorPacket packet;
 m=first;assert(!modelSend(&m,(DirectPlan){.count=1,.step={{.cell=24}}},0)&&m.locked&&!m.attempted);
 assert(monitorPacket(&first.verified,(DirectStep){16,0,INT16_MIN},&packet));
 assert(!memcmp(packet.setup,(uint8_t[]){0x21,1,16,1,0,0x3c,2,0},8));
 assert(packet.value[0]==0&&packet.value[1]==128);
 assert(!monitorPacket(&first.verified,(DirectStep){0,0,INT16_MIN},&packet));
 assert(!monitorPacket(&first.verified,(DirectStep){24,0,INT16_MIN},&packet));
 m=first;DirectSettings off=first.settings;off.enabled[0]=2;
 assert(modelApply(&m,off,0)&&m.attempted==1&&m.device.dsp[4]==INT16_MIN);
 assert(modelRestore(&m,&first)&&m.device.dsp[4]==0&&m.device.usb.gain[4][0]==0);
 m=first;m.device.usb.gain[5][1]=-100;assert(!modelApply(&m,x,0)&&m.locked&&!m.attempted);assert(!modelRestore(&m,&first));
 m=first;m.device.generation++;assert(!modelApply(&m,x,0)&&m.locked);
 assert(!modelRestore(&m,&first));
 m=first;m.device.dsp[0]=-12;assert(!modelApply(&m,x,0)&&m.locked);
 assert(!modelRestore(&m,&first));
 m=first;m.device.usb.route[0]=1;assert(!modelApply(&m,x,0)&&m.locked);
 assert(!modelRestore(&m,&first));
 m=first;m.trusted=false;assert(!modelApply(&m,x,0)&&m.locked);
 VirtualMixer silent=first.device;
 for(int j=0;j<24;j++)silent.dsp[j]=INT16_MIN;
 assert(!modelStart(&m,&first.ref,first.settings,silent)&&m.locked);
 MixState ref=first.ref;
 ref.solo[0]=1u<<4;ref.mute[1]=1u<<5;
 x.enabled[0]=2;
 Matrix z;
 assert(directTarget(&ref,x,&z));
 for(int i=4;i<6;i++)for(int b=0;b<2;b++)assert(z.gain[i][b]==INT16_MIN);
 assert(z.gain[5][2]==INT16_MIN&&z.gain[5][3]==INT16_MIN);
 ref=first.ref;ref.mono=1;
 Matrix mono=audibleMix(&ref);
 VirtualMixer d=first.device;
 for(int j=0;j<24;j++)d.dsp[j]=mono.gain[j%6][j/6];
 assert(modelStart(&m,&ref,first.settings,d));
 assert(!modelApply(&m,x,0));
 x.link=true;assert(modelApply(&m,x,0));assert(!modelApply(&m,first.settings,0));
 m=first;x=first.settings;x.level[1][1]=-12*256;
 assert(modelApply(&m,x,0)&&m.last.count==1&&m.device.dsp[23]==-3072);
 x.link=false;assert(modelApply(&m,x,0)&&m.device.dsp[23]==-4614);
 ids[5]=4;assert(!modelDemo(&m,ids));
 puts("23040 route/state round trips, 8 delivery faults, safety checks OK");
}
