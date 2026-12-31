#pragma once
#include "mix72.h"
// Only the 16AL layout. Never probe an alternate selector or change routing.
typedef struct {const char *stage; int dawCount,slot,bus;} MixRead80;
static IOReturn fetchObserved80(Forte d,Matrix *m,MixRead80 *report){
 *report=(MixRead80){"attachment",0,-1,-1};
 if(!mixConnection||attachmentID()!=mixConnection)return kIOReturnNoDevice;
 mixerAddress=0x3c00;gainSelector=0x100;
 for(int i=0;i<6;i++){
  report->stage="route-read";report->slot=i;report->bus=-1;
  IOReturn e=matrixTransfer(d,i,4,&m->route[i],0);
  if(e)return e;
  report->stage="route-mismatch";
  if(m->route[i]!=i)return kIOReturnUnsupported;
  for(int b=0;b<4;b++){
   report->stage="gain-read";report->bus=b;
   e=matrixTransfer(d,i,b,&m->gain[i][b],0);
   if(e)return e;
   if(i<4)report->dawCount++;
  }
 }
 report->stage="attachment";report->slot=report->bus=-1;
 if(attachmentID()!=mixConnection)return kIOReturnNoDevice;
 if(!mix72Valid(m)){report->stage="invalid-matrix";return kIOReturnUnsupported;}
 report->stage="complete";return 0;
}
static IOReturn fetch72(Forte d,Matrix *m){
 MixRead80 ignored;
 return fetchObserved80(d,m,&ignored);
}
static IOReturn update72(Forte d,Matrix *actual,const Matrix *target){
 Matrix seen;
 if(!mix72Valid(target))return kIOReturnBadArgument;
 IOReturn e=fetch72(d,&seen);
 if(e)return e;
 if(memcmp(&seen,actual,sizeof seen))return kIOReturnNotReady;
 e=applyMix(d,actual,target);
 if(e)return e;
 if(attachmentID()!=mixConnection)return kIOReturnNoDevice;
 return memcmp(actual,target,sizeof *actual)?kIOReturnIOError:0;
}
