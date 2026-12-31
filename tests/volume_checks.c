#include "meter.h"
#include "volume.h"
#include "strip.h"
#include <assert.h>
static int16_t gain[4];
static int failures,failAtGain,failRead,reads,writes,lastLed;
static IOReturn mock(void *dev,IOUSBDevRequestTO *r){
 if(r->wIndex==0x3c00){
  assert(r->bmRequestType==0x21&&r->bRequest==3&&r->wLength==1&&r->wValue==5);
  lastLed=*(UInt8*)r->pData;
 }else{
  int ch=r->wValue-0x201;
  assert(r->wIndex==0xa00&&r->bRequest==1&&ch>=0&&ch<4&&r->wLength==2);
  if(r->bmRequestType==0xa1){
   if(++reads==failRead){failures++;return kIOReturnTimeout;}
   memcpy(r->pData,gain+ch,2);
  }else{
   assert(r->bmRequestType==0x21);
   if(++writes==failAtGain){failures++;return kIOReturnTimeout;}
   memcpy(gain+ch,r->pData,2);
  }
 }
 r->wLenDone=r->wLength;return 0;
}
int main(){
 IOUSBDeviceInterface500 driver={.DeviceRequestTO=mock},*p=&driver;
 Outputs o={0}; UInt16 s[18]={0}; Frame f;
 for(int i=0;i<4;i++)o.raw[i]=gain[i]=-256*(i+1);
 for(int key=0;key<256;key++){
  s[11]=key;
  assert(!handlePanel(&p,&o,s));
  if(key&0x1e)assert(o.pair==((key&0x1e)==8?0:(key&0x1e)==4?1:2));
 }
 assert(!writes);
 s[11]=16;assert(!handlePanel(&p,&o,s)&&lastLed==0xe&&o.pair==NO_PAIR);
 s[11]=2;assert(!handlePanel(&p,&o,s)&&lastLed==7&&o.pair==NO_PAIR);
 assert(!writes);
 s[11]=8;s[10]=255;
 assert(!handlePanel(&p,&o,s)&&lastLed==13&&gain[0]==-512&&gain[1]==-768);
 s[11]=4;s[10]=1;
 assert(!handlePanel(&p,&o,s)&&lastLed==11&&gain[2]==-512&&gain[3]==-768);
 int16_t snapshot[4];memcpy(snapshot,gain,sizeof gain);
 for(int i=1;i<=2;i++){
  failAtGain=writes+i;
  assert(nudge(&p,&o,-2)!=0&&!memcmp(snapshot,gain,sizeof gain));
 }
 for(int i=1;i<=4;i++){
  failRead=reads+i;
  assert(nudge(&p,&o,-2)!=0&&!memcmp(snapshot,gain,sizeof gain));
 }
 assert(failures==6);
 assert(!nudge(&p,&o,127)&&gain[2]==0&&gain[3]==-256);
 assert(!nudge(&p,&o,1)&&gain[2]==0&&gain[3]==-256);
 for(int i=0;i<50;i++)assert(!nudge(&p,&o,-10));
 assert(gain[2]==-32512&&gain[3]==INT16_MIN);
 for(int i=0;i<4;i++)gain[i]=o.raw[i]=-256*(i+20);
 assert(!monitorAction(&p,&o,0)&&muted(&o,0));
 assert(!monitorAction(&p,&o,2)&&muted(&o,1));
 assert(gain[0]==-5120&&gain[1]==-5376);
 assert(!monitorAction(&p,&o,2)&&muted(&o,0));
 assert(gain[2]==-5632&&gain[3]==-5888);
 assert(!monitorAction(&p,&o,0)&&!muted(&o,0));
 assert(!dimOutput(&p,&o,0)&&gain[0]==-8192&&gain[1]==-8448);
 assert(!dimOutput(&p,&o,0)&&gain[0]==-5120&&gain[1]==-5376);
 assert(gain[2]==-5632&&gain[3]==-5888);
 puts("PASS: -12 dB dim and exact stereo restore");
 Outputs prior={.known=1,.raw={INT16_MIN,INT16_MIN,-9216,-9216},
                .saved={-5120,-5376},.savedMask=1,.dimMask=2};
 Outputs reset={0};
 memset(gain,0,sizeof gain);
 assert(!guardReconnect(&p,&prior,&reset));
 assert(reset.savedMask==1&&reset.dimMask==2&&muted(&reset,0));
 assert(!monitorAction(&p,&reset,0)&&gain[0]==-5120&&gain[1]==-5376);
 assert(!dimOutput(&p,&reset,1)&&gain[2]==-6144&&gain[3]==-6144);
 Outputs quieter={.raw={INT16_MIN,INT16_MIN,-10240,-9216}};
 assert(!guardReconnect(&p,&prior,&quieter)&&!quieter.dimMask);
 puts("PASS: reconnect preserves mute restore and dim only for matching pairs");
 for(int i=0;i<4;i++)gain[i]=o.raw[i]=-256*(i+20);
 o.pair=MAIN_PAIR;
 assert(!monitorAction(&p,&o,2)&&muted(&o,0)&&!muted(&o,1));
 assert(!monitorAction(&p,&o,2)&&muted(&o,1)&&!muted(&o,0));
 failAtGain=writes+2;
 assert(monitorAction(&p,&o,2)&&muted(&o,1)&&gain[2]==INT16_MIN&&gain[3]==INT16_MIN);
 puts("PASS: independent mute, stereo restore, swap, failed attenuation blocks restore");
 for(int x=-32768;x<=0;x+=128){
  for(int i=0;i<4;i++)o.raw[i]=x;
  render(f,s);outputStrip(f,o);
 }
 for(int i=0;i<256;i++)if(i!=5&&i!=0x13&&i!=0x15)assert(panelCommand(&p,i,1)==kIOReturnBadArgument);
 puts("PASS: 256 touch states, encoder direction, stereo isolation, clipping, 6 fault rollbacks, OLED bounds, command filter");
 return 0;
}
