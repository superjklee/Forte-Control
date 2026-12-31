#include "usb.h"
#include <assert.h>
static uint64_t token=7;
#define attachmentID() token
#include "mixer.h"
#include "mix72_usb.h"
static int writes,cut,requests,failAt;
static Matrix device;
static IOReturn io(void *d,IOUSBDevRequestTO *r){
 if(++requests==failAt)return kIOReturnIOError;
 if(r->wIndex==0x3200){
  assert(r->bmRequestType==0xa1);
  *(int8_t*)r->pData=r->wValue-0x600;
 }else{
  assert(r->wIndex==0x3c00&&r->wValue>=256&&r->wValue<280);
  int n=r->wValue-256;
  int16_t *v=&device.gain[n/4][n%4];
  if(r->bmRequestType==0xa1)memcpy(r->pData,v,2);
  else{writes++;memcpy(v,r->pData,2);if(writes==cut)token++;}
 }
 r->wLenDone=r->wLength;return 0;
}
int main(void){
 IOUSBDeviceInterface500 driver={.DeviceRequestTO=io},*p=&driver;
 mixConnection=token;
 device=d71Matrix(1);
 Matrix m=device,t=m;
 MixRead80 report;
 assert(!fetchObserved80(&p,&m,&report)&&requests==30&&report.dawCount==16&&!writes);
 requests=0;failAt=9;
 assert(fetchObserved80(&p,&m,&report)==kIOReturnIOError&&requests==9&&report.dawCount==6&&!writes);
 assert(report.slot==1&&report.bus==2&&!strcmp(report.stage,"gain-read"));
 failAt=0;
 puts("PASS 30 GETs, 16 DAW values; partial 6/16, zero writes");
 t.gain[1][0]=-1024;
 assert(!update72(&p,&m,&t)&&writes==1);
 device.gain[0][0]=-512;
 assert(update72(&p,&m,&t)&&writes==1);
 m=device;cut=2;
 t.gain[1][1]=-512;
 assert(update72(&p,&m,&t)&&writes==2);
 puts("real transport mock, stale values and attachment change OK");
}
