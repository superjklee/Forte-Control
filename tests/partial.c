#define MOCK_FRAME
#include "meter.h"
#include <assert.h>
static Frame screen;
static int pos,requests;
static IOReturn acceptPart(void *self,IOUSBDevRequestTO *r){
 requests++;
 if(r->wValue==3)pos=*(UInt16 *)r->pData;
 else if(r->wValue==4){
  assert(pos+256<=N&&r->wLength==512);
  memcpy(screen+pos,r->pData,512);pos+=256;
 }else assert(r->wValue==1);
 r->wLenDone=r->wLength; return 0;
}
int main(){
 IOUSBDeviceInterface500 driver={.DeviceRequestTO=acceptPart},*p=&driver;
 Frame prev={0},next={0};
 for(int j=0;j<100;j++){
  for(int i=0;i<N;i+=13+j*103) next[i]=i+j;
  assert(!updateFrame(&p,next,j?prev:NULL)&&!memcmp(screen,next,sizeof next));
  memcpy(screen,prev,sizeof screen);
  int cursor=0;
  while(cursor<N){
   requests=0;
   assert(!sendSlice(&p,next,j?prev:NULL,&cursor));
   assert(requests<=17);
  }
  assert(!memcmp(screen,next,sizeof next));
  memcpy(prev,next,sizeof prev);requests=0;
  assert(!updateFrame(&p,next,prev)&&requests==0);
 }
 puts("PASS: 100 full and partial frames, exact data, unchanged frames skipped");
}
