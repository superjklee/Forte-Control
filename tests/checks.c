#define MOCK_FRAME
// Hardware-free tests. Mock the USB driver and validate every request.
#include "meter.h"
#include <assert.h>
static int calls, failAt;
static Frame fixture;
static IOReturn mock(void *dev,IOUSBDevRequestTO *r){
 assert(r->bRequest==3 && r->wIndex==0x3c00);
 assert(r->bmRequestType==0x21);
 calls++;
 if(calls==1)assert(r->wValue==1&&r->wLength==1&&*(UInt8*)r->pData==1);
 else if(calls==2)assert(r->wValue==3&&r->wLength==2&&*(UInt16*)r->pData==0);
 else assert(calls<=82&&r->wValue==4&&r->wLength==512&&r->pData==fixture+256*(calls-3));
 if(calls==failAt)return kIOReturnNotResponding;
 r->wLenDone=r->wLength;
 return 0;
}
int main(){
 IOUSBDeviceInterface500 driver={.DeviceRequestTO=mock},*p=&driver;
 UInt16 s[18]={0};
 assert(db(0)==-96 && db(65535)==0 && fabs(db(32768)+6.02)<0.01);
 for(int k=0;k<6;k++){
  memset(s,0,sizeof s);s[channels[k]]=65535;render(fixture,s);
  for(int j=0;j<6;j++){
   int x=j/2*56+3+21*(j%2);
   assert(fixture[N-1-18*W-x]==(j==k?0xf986:0x21e7));
  }
 }
 for(int j=0;j<6;j++){
  displaySweep(s,j/7.5);
  assert(s[channels[j]]>65000);
 }
 assert(!showFrame(&p,fixture)&&calls==82);
 for(failAt=1;failAt<=82;failAt++){
  calls=0;assert(showFrame(&p,fixture)==kIOReturnNotResponding&&calls==failAt);
 }
 for(int op=0;op<=255;op++)
  assert(displayRequest(&p,op,fixture,4096)==kIOReturnBadArgument);
 puts("PASS: meter scale, six channels, 40960 bytes, 82 failure points, command filter");
}
