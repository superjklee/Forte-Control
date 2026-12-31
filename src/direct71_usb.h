#pragma once
#include "direct71.h"
typedef struct {Forte device;uint64_t id;IOReturn error;} D71Bus;
static int d71USB(void *context,int op,int n,int16_t *value){
 D71Bus *bus=context;
 if(!bus->device||!bus->id||op<0||op>2||
    (op?(n<16||n>23):(n<0||n>5))||
    (op==2&&*value!=INT16_MIN&&*value!=-1542&&*value!=0))return -1;
 UInt8 route=255;
 IOUSBDevRequestTO req={op==2?0x21:0xa1,1,op?0x100+n:0x600+n,
  op?0x3c00:0x3200,op?2:1,op?(void*)value:(void*)&route,0,250,300};
 usleep(12000);
 if(attachmentID()!=bus->id)return -1;
 bus->error=timedUSB(bus->device,&req,op==2?"direct-write":"direct-read");
 if(bus->error||req.wLenDone!=req.wLength||attachmentID()!=bus->id)return -1;
 if(!op)*value=route;
 return 0;
}
