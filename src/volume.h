#pragma once
#include "usb.h"
#include <stdint.h>
#include <unistd.h>
// Forte output feature unit 10. 1/2 monitors, 3/4 headphones.
static IOReturn gainTransfer(Forte d,int channel,int16_t *raw,int write){
 if(channel<1||channel>4||!raw||(write&&*raw>0))return kIOReturnBadArgument;
 IOUSBDevRequestTO r={write?0x21:0xa1,1,0x0200+channel,0x0a00,2,raw,0,250,300};
 // Pace control transfers on the shared USB endpoint.
 usleep(3500);
 IOReturn e=timedUSB(d,&r,write?"gain-write":"gain-read");
 if(!e)usleep(1500);
 return e?e:r.wLenDone==2?0:kIOReturnUnderrun;
}
static IOReturn readAll(Forte d,int16_t *s){
 for(int i=0;i<4;i++){
  IOReturn e=gainTransfer(d,i+1,s+i,0);
  if(e)return e;
 }
 return 0;
}
static IOReturn readPair(Forte d,int first,int16_t *raw){
 for(int i=first;i<first+2;i++){
  IOReturn e=gainTransfer(d,i+1,&raw[i],0);
  if(e)return e;
 }
 return 0;
}
// Volatile front-panel ownership and capacitive key illumination only.
static IOReturn panelCommand(Forte d,int command,UInt8 value){
 if(!((command==0x13||command==0x15)&&value==1)&&
    !(command==5&&(value==0xff||value==0xd||value==0xb||value==0xe||value==0x7)))return kIOReturnBadArgument;
 IOUSBDevRequestTO r={0x21,3,command,0x3c00,1,&value,0,250,300};
 // Pace control transfers on the shared USB endpoint.
 usleep(3500);
 IOReturn e=timedUSB(d,&r,"panel");
 if(!e)usleep(1500);
 return e?e:r.wLenDone==1?0:kIOReturnUnderrun;
}
#include <string.h>
enum {MAIN_PAIR=0, HP_PAIR=1, NO_PAIR=2};
typedef struct {
 int pair;
 int16_t raw[4];
 int16_t saved[4];
 int savedMask;
 int dimMask;
 UInt8 previous;
 UInt8 selectedTouch;
 int turns, touches; int known;
} Outputs;

static int muted(const Outputs *o,int pair){
 return o->raw[2*pair]==INT16_MIN&&o->raw[2*pair+1]==INT16_MIN;
}
// Preserve the mismatch guard. Publish the readback without replaying a toggle.
static int changedOutput(Outputs *o,const int16_t *actual,int pair){
 int first=pair*2;
 if(!memcmp(actual+first,o->raw+first,2*sizeof(int16_t)))return 0;
 memcpy(o->raw+first,actual+first,2*sizeof(int16_t));
 o->savedMask&=~(1<<pair);
 o->dimMask&=~(1<<pair);
 return 1;
}
static IOReturn dimOutput(Forte d,Outputs *o,int pair){
 if(pair<0||pair>1||muted(o,pair))return kIOReturnNotReady;
 int first=pair*2,mask=1<<pair;
 int16_t actual[4];
 IOReturn e=readPair(d,first,actual);
 if(e)return e;
 if(changedOutput(o,actual,pair))return kIOReturnNotReady;
 int shift=(o->dimMask&mask)?12*256:-12*256;
 int16_t values[2];
 for(int i=0;i<2;i++){
  int value=actual[first+i]+shift;
  if(value>0||value<=INT16_MIN)return kIOReturnNotReady;
  values[i]=value;
 }
 for(int i=0;i<2;i++){
  e=gainTransfer(d,first+i+1,values+i,1);
  if(e)return e;
 }
 e=readPair(d,first,o->raw);
 if(e)return e;
 if(memcmp(o->raw+first,values,sizeof values))return kIOReturnIOError;
 o->dimMask^=mask;
 return 0;
}

// A switch must finish and verify attenuation before restoring the other pair.
static IOReturn setMuted(Forte d,Outputs *o,int pair,int mute){
 int first=pair*2;
 int16_t target[2];
 if(muted(o,pair)==mute)return 0;
 for(int i=0;i<2;i++){
  int ch=first+i;
  if(o->raw[ch]>0)return kIOReturnBadArgument;
  if(mute)o->saved[ch]=o->raw[ch];
  target[i]=mute?INT16_MIN:(o->savedMask&(1<<pair))?o->saved[ch]:-36*256;
 }
 if(mute)o->savedMask|=1<<pair;
 for(int i=0;i<2;i++){
  IOReturn e=gainTransfer(d,first+i+1,&target[i],1);
  if(e)return e;
 }
 IOReturn e=readPair(d,first,o->raw);
 if(e)return e;
 return memcmp(target,o->raw+first,sizeof target)?kIOReturnIOError:0;
}

static IOReturn monitorAction(Forte d,Outputs *o,int action){
 if(action<0||action>2)return kIOReturnBadArgument;
 int16_t actual[4];
 IOReturn e=readAll(d,actual);
 if(e)return e;
 int changed=changedOutput(o,actual,0);
 if(changedOutput(o,actual,1)||changed)return kIOReturnNotReady;
 if(action<2)return setMuted(d,o,action,!muted(o,action));
 if(muted(o,MAIN_PAIR)&&muted(o,HP_PAIR))return kIOReturnNotReady;
 int target=muted(o,MAIN_PAIR)?MAIN_PAIR:muted(o,HP_PAIR)?HP_PAIR:o->pair==MAIN_PAIR?HP_PAIR:MAIN_PAIR;
 e=setMuted(d,o,1-target,1);
 if(e)return e;
 return setMuted(d,o,target,0);
}

// Keep the existing left/right offset. Only an explicit turn can raise a level.
// A one-channel failure triggers rollback, never a blind repeat of a delta.
static IOReturn nudgeHalf(Forte d,Outputs *o,int steps){
 if(o->pair!=MAIN_PAIR&&o->pair!=HP_PAIR)return kIOReturnBadArgument;
 if(!steps)return 0;
 int first=o->pair*2;
 int16_t before[4],next[4];
 memcpy(before,o->raw,sizeof before);
 IOReturn e=readPair(d,first,before); if(e)return e;
 memcpy(next,before,sizeof next);
 int delta=(steps>12?12:steps< -20?-20:steps)*128;
 int limit=o->dimMask&(1<<o->pair)?-12*256:0;
 for(int i=first;i<first+2;i++){
  if(before[i]>0)return kIOReturnBadArgument;
  if(delta>0&&before[i]+delta>limit)delta=before[i]>=limit?0:limit-before[i];
  if(before[i]+delta<INT16_MIN)delta=INT16_MIN-before[i];
 }
 if(!delta){memcpy(o->raw,before,sizeof before);return 0;}
 for(int i=first;i<first+2;i++){
  next[i]+=delta;
  e=gainTransfer(d,i+1,&next[i],1);
  if(e)break;
 }
 if(!e)e=readPair(d,first,o->raw);
 if(!e&&memcmp(next+first,o->raw+first,2*sizeof(int16_t)))e=kIOReturnIOError;
 if(e==kIOReturnNoDevice||e==kIOReturnNotResponding||e==kIOUSBTransactionTimeout)return e;
 if(e){
  for(int i=first;i<first+2;i++){
   int16_t actual;
   if(!gainTransfer(d,i+1,&actual,0)&&actual==next[i]&&actual!=before[i])
    gainTransfer(d,i+1,&before[i],1);
  }
  readPair(d,first,o->raw);
 }else o->turns++;
 return e;
}
static inline IOReturn nudge(Forte d,Outputs *o,int steps){
 return nudgeHalf(d,o,2*(steps>6?6:steps< -10?-10:steps));
}
static IOReturn selectOutput(Forte d,Outputs *o,int pair){
 if(pair<0||pair>NO_PAIR)return kIOReturnBadArgument;
 IOReturn e=panelCommand(d,5,pair==MAIN_PAIR?0xd:pair==HP_PAIR?0xb:0xff);
 if(!e){o->pair=pair;o->selectedTouch=pair==MAIN_PAIR?8:pair==HP_PAIR?4:0;}
 return e;
}
static IOReturn handlePanelUnits(Forte d,Outputs *o,const UInt16 *s,int halfUnits){
 const UInt8 *bytes=(const UInt8*)s;
 int turn=(int8_t)bytes[20];
 UInt8 touch=bytes[22]&0x1e;
 if(touch!=o->previous){
  o->previous=touch;
  if(touch){
   int pair=touch==8?MAIN_PAIR:touch==4?HP_PAIR:NO_PAIR;
   o->touches++;
   IOReturn e=0;
   if(touch==16||touch==2){
    if(o->selectedTouch!=touch)e=panelCommand(d,5,touch==16?0xe:0x7);
    o->pair=NO_PAIR;
    if(!e)o->selectedTouch=touch;
   }else if(o->selectedTouch!=touch||pair!=o->pair)e=selectOutput(d,o,pair);
   if(e){o->pair=NO_PAIR;return e;}
  }
 }
 if(turn&&o->pair!=NO_PAIR){
  // Ignore further outward turns at a known hard limit. The periodic
  // read still detects changes from another controller.
  int bound=turn<0?INT16_MIN:0;
  if(o->known&&(o->raw[2*o->pair]==bound||o->raw[2*o->pair+1]==bound))return 0;
  IOReturn e=halfUnits?nudgeHalf(d,o,turn):nudge(d,o,turn);
  o->known=!e;
  return e;
 }
 return 0;
}

static IOReturn handlePanel(Forte d,Outputs *o,const UInt16 *s){
 return handlePanelUnits(d,o,s,0);
}

// A bus reset can return all outputs to unity. During this app session,
// restore only attenuation. Never increase a quieter channel or auto-unmute.
static IOReturn guardReconnect(Forte d, const Outputs *prior, Outputs *now){
 if(!prior->known)return 0;
 for(int i=0;i<4;i++){
  int16_t target=prior->raw[i];
  if(target>=now->raw[i]||target>0)continue;
  IOReturn err=gainTransfer(d,i+1,&target,1);
  if(err)return err;
  err=gainTransfer(d,i+1,&now->raw[i],0);
  if(err)return err;
  if(now->raw[i]>target)return kIOReturnIOError;
 }
 // Restore the controls only when the device confirms the previous pair.
 // A quieter external setting takes precedence over a remembered level.
 for(int pair=0;pair<2;pair++){
  int first=pair*2,mask=1<<pair;
  if(memcmp(now->raw+first,prior->raw+first,2*sizeof(int16_t)))continue;
  now->dimMask|=prior->dimMask&mask;
  if(muted(now,pair)&&(prior->savedMask&mask)){
   memcpy(now->saved+first,prior->saved+first,2*sizeof(int16_t));
   now->savedMask|=mask;
  }
 }
 return 0;
}

// Accumulate encoder travel per output. A selection change cancels old
// pending travel so that no gain command can leak into the other pair.
// One encoder tick is one half-dB unit, regardless of speed.
typedef struct { int pending; double lastCommit; } Dial;
static IOReturn processDial(Forte d,Outputs *o,Dial *dial,const UInt16 *packet,double t,int *applied){
 UInt16 control[18];memcpy(control,packet,sizeof control);
 UInt8 *b=(UInt8*)control;
 int delta=(int8_t)b[20];b[20]=0;
 *applied=0;
 int prev=o->pair;
 IOReturn e=handlePanel(d,o,control);
 if(e||o->pair!=prev||o->pair==NO_PAIR)dial->pending=0;
 if(e||o->pair==NO_PAIR)return e;
 if(delta){
  if(dial->pending*delta<0)dial->pending=0;
  // Do not queue a large volume rise after the user stops.
  dial->pending+=delta;
  if(dial->pending>12)dial->pending=12;
  if(dial->pending< -20)dial->pending=-20;
 }
 if(!dial->pending||t-dial->lastCommit<0.30)return 0;
 int step=dial->pending;
 dial->pending=0;dial->lastCommit=t;
 *applied=step;
 b[20]=(UInt8)step;
 return handlePanelUnits(d,o,control,1);
}

// Only the tested quiet Main / muted HP configuration qualifies.
static IOReturn syncStartupMain(Forte d,int previouslyKnown,const int16_t initial[4]){
 if(previouslyKnown)return 0;
 int16_t a[4];
 if(initial[2]!=INT16_MIN||initial[3]!=INT16_MIN)return 0;
 for(int i=0;i<2;i++)if(initial[i]==INT16_MIN||initial[i]>-36*256)return 0;
 for(int i=0;i<2;i++){
  IOReturn e=readAll(d,a);
  if(e)return e;
  if(memcmp(a,initial,sizeof a))return kIOReturnNotReady;
  e=gainTransfer(d,i+1,a+i,1);
  if(e)return e;
 }
 IOReturn e=readAll(d,a);
 return e?e:memcmp(a,initial,sizeof a)?kIOReturnIOError:0;
}
