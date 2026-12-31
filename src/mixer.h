#pragma once
#include "usb.h"
#include <stdint.h>
#include <unistd.h>
#include <string.h>
#include <math.h>

#include "mix_math.h"
static uint64_t mixConnection;
static UInt16 mixerAddress;
static UInt16 gainSelector=0x100;
static UInt16 findMixer(const UInt8 *bytes,size_t length){
 UInt16 found=0;
 int interface=-1;
 while(length>=2){
  int n=bytes[0];
  if(n<2||n>length)return 0;
  if(bytes[1]==4&&n>=9)interface=bytes[5]==1&&bytes[6]==1?bytes[2]:-1;
  if(interface>=0&&bytes[1]==0x24&&n>=6&&bytes[2]==4){
   int offset=5+bytes[4];
   if(offset>=n)return 0;
   fprintf(stderr,"Forte mixer unit=%02x interface=%d channels=%u\n",bytes[3],interface,bytes[offset]);
   if(bytes[offset]==4){
    if(found||!bytes[3])return 0;
    found=(bytes[3]<<8)|interface;
   }
  }
  length-=n;bytes+=n;
 }
 return length?0:found;
}
static IOReturn detectMixer(Forte d){
 IOUSBConfigurationDescriptorPtr descriptor=NULL;
 mixerAddress=0;
 IOReturn err=(*d)->GetConfigurationDescriptorPtr(d,0,&descriptor);
 if(err)return err;
 if(!descriptor)return kIOReturnNotReady;
 mixerAddress=findMixer((const UInt8*)descriptor,USBToHostWord(descriptor->wTotalLength));
 return mixerAddress?0:kIOReturnUnsupported;
}

static IOReturn matrixTransfer(Forte d,int slot,int bus,int16_t *value,int write){
 if(slot<0||slot>=6||bus<0||bus>4||(write&&(bus==4||*value>0)))
  return kIOReturnBadArgument;
 int routing=bus==4;
 if(!mixerAddress)return kIOReturnNotReady;
 int8_t source=0;
 IOUSBDevRequestTO req={write?0x21:0xa1,1,routing?0x600+slot:gainSelector+slot*4+bus,
                        routing?0x3200:mixerAddress,routing?1:2,routing?(void*)&source:(void*)value,0,250,300};
 usleep(12000);
 if(mixConnection&&attachmentID()!=mixConnection)return kIOReturnNoDevice;
 IOReturn err=timedUSB(d,&req,write?"mixer-write":"mixer-read");
 if(err||req.wLenDone!=req.wLength)fprintf(stderr,"Forte mixer slot=%d bus=%d index=%04x value=%04x status=%08x length=%u\n",slot,bus,req.wIndex,req.wValue,err,(unsigned)req.wLenDone);
 if(err)return err;
 if(req.wLenDone!=req.wLength)return kIOReturnUnderrun;
 if(routing)*value=source;
 return 0;
}

static IOReturn readMatrix(Forte d,Matrix *matrix){
 Matrix actual={0};
 IOReturn detection=detectMixer(d);
 if(detection)return detection;
 int audible=0;
 gainSelector=0x100;
 for(int i=0;i<6;i++){
  IOReturn err=matrixTransfer(d,i,4,&actual.route[i],0);
  if(err)return err;
  fprintf(stderr,"Forte mixer route[%d]=%d\n",i,actual.route[i]);
  if(actual.route[i]<-1||actual.route[i]>5)return kIOReturnUnsupported;
  for(int j=0;j<4;j++){
   err=matrixTransfer(d,i,j,&actual.gain[i][j],0);
   if(err)return err;
   if(actual.gain[i][j]>0)return kIOReturnUnsupported;
   fprintf(stderr,"Forte mixer [%d,%d] raw=%d\n",i,j,actual.gain[i][j]);
   audible+=actual.gain[i][j]!=INT16_MIN;
  }
 }
 if(!audible){
  // Older Focusrite units expose the matrix with selector zero.
  // Do not write with an unverified selector.
  gainSelector=0;
  for(int i=0;i<6;i++)for(int j=0;j<4;j++){
   IOReturn err=matrixTransfer(d,i,j,&actual.gain[i][j],0);
   if(err)return err;
   fprintf(stderr,"Forte mixer alt [%d,%d] raw=%d\n",i,j,actual.gain[i][j]);
   if(actual.gain[i][j]>0)return kIOReturnUnsupported;
   audible+=actual.gain[i][j]!=INT16_MIN;
  }
  if(!audible)return kIOReturnNotReady;
 }
 *matrix=actual;
 return 0;
}

// Read only. Use the controller's USB queue, never a second device owner.
static inline IOReturn probeMix(Forte d,Matrix *result){
 UInt16 before[18]={0},after[18]={0};
 IOReturn err=statusForte(d,before);
 if(err)return err;
 err=readMatrix(d,result);
 if(err&&err!=kIOReturnNotReady)return err;
 IOReturn status=statusForte(d,after);
 if(status)return status;
 fprintf(stderr,"Forte probe selector=%04x result=%08x\n",gainSelector,err);
 for(int i=0;i<10;i++){
  fprintf(stderr,"Forte probe meter[%d] before=%u after=%u\n",i,before[i],after[i]);
 }
 return err;
}

// Check the source and the previous value again before a write.
static IOReturn changeMix(Forte d,Matrix *matrix,int slot,int bus,int16_t target){
 if(!gainSelector)return kIOReturnNotPermitted;
 if(slot<0||slot>=6||bus<0||bus>=4||target>0)return kIOReturnBadArgument;
 int16_t source,old;
 IOReturn err=matrixTransfer(d,slot,4,&source,0);
 if(err)return err;
 if(source<0||source!=matrix->route[slot])return kIOReturnNotReady;
 err=matrixTransfer(d,slot,bus,&old,0);
 if(err)return err;
 if(old!=matrix->gain[slot][bus])return kIOReturnNotReady;
 if(old==target)return 0;
 err=matrixTransfer(d,slot,bus,&target,1);
 if(err)return err;
 err=matrixTransfer(d,slot,bus,&old,0);
 if(err)return err;
 matrix->gain[slot][bus]=old;
 return old==target?0:kIOReturnNotReady;
}

static IOReturn applyMix(Forte d,Matrix *current,const Matrix *target){
 if(!gainSelector)return kIOReturnNotPermitted;
 if(memcmp(current->route,target->route,sizeof current->route))return kIOReturnNotReady;
 // Verify every affected route before changing the first one.
 for(int i=0;i<6;i++){
  if(!memcmp(current->gain[i],target->gain[i],sizeof current->gain[i]))continue;
  int16_t route;
  IOReturn err=matrixTransfer(d,i,4,&route,0);
  if(err)return err;
  if(route<0||route!=current->route[i])return kIOReturnNotReady;
  for(int j=0;j<4;j++){
   if(current->gain[i][j]==target->gain[i][j])continue;
   if(target->gain[i][j]>0)return kIOReturnBadArgument;
   int16_t actual;
   err=matrixTransfer(d,i,j,&actual,0);
   if(err)return err;
   if(actual!=current->gain[i][j])return kIOReturnNotReady;
  }
 }
 // Lower all affected paths before raising any. Stop on the first failure.
 for(int pass=0;pass<2;pass++){
  for(int i=0;i<6;i++)for(int j=0;j<4;j++){
   int16_t value=target->gain[i][j],old=current->gain[i][j];
   if(value==old||(value>old)!=pass)continue;
   IOReturn err=changeMix(d,current,i,j,value);
   if(err)return err;
  }
 }
 return 0;
}

// A linked pair uses one common level and balance, with hard separation
// of the left and right sources in the two output buses.
static double balanceOf(const Matrix *m,int row,int pair,int linked){
 int first=pair*2;
 int left=linked?m->gain[row&~1][first]:m->gain[row][first];
 int right=linked?m->gain[row|1][first+1]:m->gain[row][first+1];
 double difference=(right-left)/(60.*256);
 return difference<-1?-1:difference>1?1:difference;
}
static int16_t panLevel(int peak,double fraction){
 if(peak==INT16_MIN||fraction>=1)return INT16_MIN;
 int result=peak-(int)lrint(fmax(0,fraction)*60*256);
 return result<INT16_MIN?INT16_MIN:result;
}
static void setBalance(Matrix *m,int row,int pair,int linked,int peak,double pan){
 int first=pair*2;
 int16_t left=panLevel(peak,pan),right=panLevel(peak,-pan);
 if(linked){
  m->gain[row&~1][first]=left;
  m->gain[row&~1][first+1]=INT16_MIN;
  m->gain[row|1][first]=INT16_MIN;
  m->gain[row|1][first+1]=right;
 }else{
  m->gain[row][first]=left;
  m->gain[row][first+1]=right;
 }
}
