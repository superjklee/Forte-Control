#include "usb.h"
#include <assert.h>
#include <unistd.h>
static int calls;
static IOReturn respond(void *unused,IOUSBDevRequest *r){
 assert(r->bmRequestType==0xa1&&r->bRequest==3&&r->wIndex==0x3c00&&r->wValue==3);
 assert(r->wLength==36);
 switch(++calls){
  case 1:r->wLenDone=36;return 0;
  case 2:usleep(12000);r->wLenDone=36;return 0;
  case 3:r->wLenDone=12;return 0;
  default:return kIOUSBTransactionTimeout;
 }
}
int main(void){
 IOUSBDeviceInterface500 driver={.DeviceRequest=respond},*p=&driver;
 UInt16 s[18]={0};
 assert(!statusForte(&p,s));assert(!statusForte(&p,s));
 assert(statusForte(&p,s)==kIOReturnUnderrun);
 assert(statusForte(&p,s)==kIOUSBTransactionTimeout&&calls==4);
 printf("PASS pid=%d 4 mock requests, including delay, short read, timeout\n",getpid());
}
