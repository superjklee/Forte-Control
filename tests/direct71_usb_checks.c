#include "usb.h"
#include <assert.h>
static uint64_t identity=71;
#define attachmentID() identity
#include "direct71_usb.h"
static int count;
static IOReturn transport(void *d, IOUSBDevRequestTO *r){
 assert(r->wIndex==0x3c00&&r->wValue==0x110&&r->bmRequestType==0x21&&r->wLength==2);
 r->wLenDone=2; count++;identity++;return 0;
}
int main(void){
 IOUSBDeviceInterface500 driver={.DeviceRequestTO=transport},*p=&driver;
 D71Bus b={&p,71,0};
 int16_t v=-1542;
 assert(d71USB(&b,2,15,&v)&&d71USB(&b,2,24,&v)&&count==0);
 assert(d71USB(&b,2,16,&v)&&count==1);
 assert(d71USB(&b,2,17,&v)&&count==1);
 puts("attachment loss and write boundaries OK");
}
