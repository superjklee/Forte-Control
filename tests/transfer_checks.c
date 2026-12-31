// Only the request transport is substituted. No locating or opening a device.
#include "usb.h"
#include "mixer_model.h"
#include <assert.h>
static MonitorPacket packet;
static unsigned calls;
static int shortReply;
static IOReturn fakeRequest(Forte fd,IOUSBDevRequestTO *r,const char *op){
 assert(!fd && !strcmp(op,"mixer-write"));
 assert(r->bmRequestType==packet.setup[0]&&r->bRequest==packet.setup[1]);
 assert(r->wValue==packet.setup[2]+256*packet.setup[3]);
 assert(r->wIndex==packet.setup[4]+256*packet.setup[5]);
 assert(r->wLength==2&&!memcmp(r->pData,packet.value,2));
 r->wLenDone=shortReply?1:2;calls++;
 return 0;
}
#define timedUSB fakeRequest
#define usleep(x) ((void)0)
#include "mixer.h"
#undef usleep
#undef timedUSB
int main(void){
 mixerAddress=0x3c00;gainSelector=0x100;
 int16_t order[]={4,5,0,1,2,3};
 for(int s=0;s<6;s++){
  MixerSession m;
  assert(modelDemo(&m,order));
  for(int b=0;b<4;b++){
   int16_t before=m.verified.gain[s][b];
   for(int k=0;k<3;k++){
    int16_t after=(int16_t[]){-1542,-3072,before==INT16_MIN?0:INT16_MIN}[k];
    assert(monitorPacket(&m.verified,(DirectStep){4*s+b,before,after},&packet));
    assert(!matrixTransfer(NULL,s,b,&after,1));
   }
  }
  int16_t temp=order[5];for(int i=5;i>0;i--)order[i]=order[i-1];order[0]=temp;
 }
 assert(calls==72);
 shortReply=1;
 int16_t value=(int16_t)(packet.value[0]+256*packet.value[1]);
 assert(matrixTransfer(NULL,5,3,&value,1)==kIOReturnUnderrun);
 puts("72 packets and one short reply OK");
}
