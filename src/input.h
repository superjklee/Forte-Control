#pragma once
#include "usb.h"

// ForteDaemon GetState: two five-byte input records after the panel bytes.
enum { MIC, LINE, INST };
static int inputMode(const UInt16 *status,int channel){
 const UInt8 *bytes=(const UInt8*)status;
 int mode=bytes[25+5*channel];
 return mode<=INST?mode:-1;
}

enum { GAIN=6, SOURCE, HPF, PHANTOM, PHASE, PAD };
static int inputValue(const UInt16 *status,int channel,int control){
 const UInt8 *bytes=(const UInt8*)status;
 int offset=control==PAD?34+channel:24+channel*5+control-GAIN;
 int value=bytes[offset];
 int limit=control==GAIN?42:control==SOURCE?2:1;
 return value<=limit?value:-1;
}
static IOReturn setInput(Forte d,int channel,int control,int expected,int value,UInt16 *status){
 if(channel<0||channel>1||control<GAIN||control>PAD)return kIOReturnBadArgument;
 int limit=control==GAIN?42:control==SOURCE?2:1;
 if(expected<0||expected>limit||value<0||value>limit)return kIOReturnBadArgument;
 IOReturn err=statusForte(d,status);
 if(err)return err;
 if(inputValue(status,channel,control)!=expected)return kIOReturnNotReady;
 if(value==expected)return 0;
 if(control==SOURCE&&inputValue(status,channel,PHANTOM)!=0)return kIOReturnNotPermitted;
 if(control==PHANTOM&&value&&(inputMode(status,channel)!=MIC||!(((const UInt8*)status)[23]&1)))
  return kIOReturnNotPermitted;
 UInt8 data[2]={channel,value};
 IOUSBDevRequestTO request={0x21,3,control,0x3c00,2,data,0,250,300};
 usleep(5000);
 err=timedUSB(d,&request,"input");
 if(err)return err;
 if(request.wLenDone!=sizeof data)return kIOReturnUnderrun;
 for(int attempt=0;attempt<3;attempt++){
  usleep(80000);
  err=statusForte(d,status);
  if(err)return err;
  if(inputValue(status,channel,control)==value)return 0;
 }
 return kIOReturnNotReady;
}

// Linked gain preserves the two preamp offsets and stops at either limit.
static IOReturn linkedGain(Forte d,int channel,int expected,int value,UInt16 *status){
 IOReturn err=statusForte(d,status);
 if(err)return err;
 int other=inputValue(status,1-channel,GAIN);
 if(other<0||inputValue(status,channel,GAIN)!=expected)return kIOReturnNotReady;
 int delta=value-expected;
 if(other+delta<0||other+delta>42)return kIOReturnNotReady;
 err=setInput(d,channel,GAIN,expected,value,status);
 if(err)return err;
 err=setInput(d,1-channel,GAIN,other,other+delta,status);
 if(err==kIOReturnNotReady)return kIOReturnIOError;
 return err;
}
