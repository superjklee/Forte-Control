#pragma once
#include <stdint.h>

// Main queue only. Times are monotonic seconds, relative to completion.
typedef struct { double due; int verified; } RecoveryProbe;
typedef enum { ProbeWait, ProbeRead, ProbeReconnect } ProbeAction;

static void scheduleProbe(RecoveryProbe *p,double now,int success){
 *p=(RecoveryProbe){.due=now+30.0,.verified=success};
}
static ProbeAction probeAction(RecoveryProbe *p,double now,uint64_t current,uint64_t failed){
 if(!current){p->verified=0;return ProbeWait;}
 if(current!=failed||p->verified){
  *p=(RecoveryProbe){0};
  return ProbeReconnect;
 }
 return now>=p->due?ProbeRead:ProbeWait;
}

// USB queue only. Never acquire panel ownership or touch the live handle.
static IOReturn probeStatusOnly(void){
 Forte candidate=connectForte();
 if(!candidate)return kIOReturnNoDevice;
 IOReturn result=(*candidate)->USBDeviceOpen(candidate);
 if(result==kIOReturnSuccess){
  UInt16 data[18]={0};
  result=statusForte(candidate,data);
  IOReturn closed=(*candidate)->USBDeviceClose(candidate);
  if(!result)result=closed;
 }
 (*candidate)->Release(candidate);
 return result;
}
