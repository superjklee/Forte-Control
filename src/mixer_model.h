#pragma once
#include "monitor_transfer.h"

// Memory-only transport. There is deliberately no device handle or USB fallback.
typedef struct {
 Matrix usb;
 int16_t dsp[24]; // bus-major, dB equivalents for the model only
 unsigned generation;
} VirtualMixer;
typedef struct {
 VirtualMixer device;
 MixState ref;
 Matrix verified,control;
 DirectSettings settings;
 DirectPlan last;
 unsigned generation,attempted;
 bool trusted,locked;
} MixerSession;

static inline Matrix modelSignal(const VirtualMixer *d){
 Matrix m=d->usb;
 for(int b=0;b<4;b++)for(int s=0;s<6;s++)m.gain[s][b]=d->dsp[b*6+s];
 return m;
}
static inline bool modelMatches(const MixerSession *m){
 Matrix active=modelSignal(&m->device);
 return m->trusted&&m->generation==m->device.generation&&
  !memcmp(&active,&m->verified,sizeof active)&&
  !memcmp(&m->control,&m->device.usb,sizeof m->control);
}
static inline bool modelStart(MixerSession *m,const MixState *ref,DirectSettings x,VirtualMixer device){
 *m=(MixerSession){.device=device,.ref=*ref,.settings=x,.generation=device.generation,.locked=true};
 Matrix expected,active=modelSignal(&device);
 if(!device.generation||!directTarget(ref,x,&expected)||memcmp(&active,&expected,sizeof active))return false;
 bool signal=false;
 for(int j=0;j<24;j++)signal|=device.dsp[j]!=INT16_MIN;
 if(!signal)return false;
 m->control=device.usb;m->verified=active;m->trusted=true;m->locked=false;
 return true;
}
// Explicit fixture. Neither the row order nor the illustrative dB values are a hardware backup.
static inline bool modelDemo(MixerSession *m,const int16_t order[6]){
 MixState ref={0};
 VirtualMixer d={.generation=1};
 DirectSettings x={.link=true,.enabled={3,3}};
 for(int s=0;s<6;s++){
  int id=order[s];
  if(id<0||id>5)return false;
  ref.base.route[s]=d.usb.route[s]=id;
  for(int b=0;b<4;b++){
   d.usb.gain[s][b]=INT16_MIN;
   d.dsp[6*b+s]=ref.base.gain[s][b]=(id%2==b%2)?0:INT16_MIN;
  }
 }
 return modelStart(m,&ref,x,d);
}
static inline bool modelSend(MixerSession *m,DirectPlan plan,unsigned dropAt){
 if(plan.count>8||!modelMatches(m))return false;
 m->last=plan;m->attempted=0;
 for(unsigned k=0;k<plan.count;k++){
  DirectStep t=plan.step[k];
  int s=t.cell/4,b=t.cell%4;
  if(!modelMatches(m)){m->locked=true;return false;}
  MonitorPacket packet;
  if(!monitorPacket(&m->verified,t,&packet)){m->locked=true;return false;}
  // Decode the setup packet in the fake receiver, separately from planning.
  unsigned n=packet.setup[2];
  int16_t payload=(int16_t)(packet.value[0]+256*packet.value[1]);
  m->device.usb.gain[n/4][n%4]=payload;
  m->control.gain[s][b]=t.after;
  m->attempted++;
  if(m->attempted!=dropAt)m->device.dsp[(n%4)*6+n/4]=payload;
  Matrix active=modelSignal(&m->device),check=m->verified;
  check.gain[s][b]=t.after;
  if(memcmp(&check,&active,sizeof check)||memcmp(&m->control,&m->device.usb,sizeof m->control)){m->locked=true;return false;}
  m->verified=active;
 }
 return true;
}
// dropAt simulates the control-side write succeeding while forwarding fails.
static inline bool modelApply(MixerSession *m,DirectSettings next,unsigned dropAt){
 if(m->locked)return false;
 if(!modelMatches(m)){m->locked=true;return false;}
 for(int p=0;p<2;p++)if(m->ref.mono&(1u<<p)){
  if(next.link!=m->settings.link||(next.enabled[p]&~m->settings.enabled[p])||
     memcmp(next.level[p],m->settings.level[p],sizeof next.level[p]))return false;
 }
 Matrix target;
 DirectPlan plan;
 if(!directTarget(&m->ref,next,&target)||!directPlan(&m->verified,&target,&plan))return false;
 if(!modelSend(m,plan,dropAt))return false;
 m->settings=next;
 return true;
}

// An explicit recovery replays only independently verified signal differences.
// A stale USB value must never be substituted for the saved audio coefficient.
static inline bool modelRecover(MixerSession *m,const MixerSession *saved,unsigned dropAt){
 if(saved->locked||!modelMatches(saved)||!modelMatches(m)||
    m->generation!=saved->generation||memcmp(&m->ref,&saved->ref,sizeof m->ref))return false;
 Matrix expected;
 DirectPlan plan;
 if(!directTarget(&saved->ref,saved->settings,&expected)||
    memcmp(&expected,&saved->verified,sizeof expected)||
    !directPlan(&m->verified,&expected,&plan))return false;
 if(!modelSend(m,plan,dropAt))return false;
 m->settings=saved->settings;
 m->locked=false;
 return true;
}
static inline bool modelRestore(MixerSession *m,const MixerSession *saved){
 return modelRecover(m,saved,0);
}
