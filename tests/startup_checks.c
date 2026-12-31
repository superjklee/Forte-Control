#define main suite_main
#include "volume_checks.c"
#undef main
int main(void){
 IOUSBDeviceInterface500 driver={.DeviceRequestTO=mock},*p=&driver;
 for(int k=0;k<10;k++){
  int16_t initial[]={-9984,-10240,INT16_MIN,INT16_MIN},before[4];
  if(k==1||k==2)initial[k-1]=INT16_MIN;
  if(k==3)initial[0]=0;
  if(k==4)initial[3]=-9984;
  memcpy(gain,initial,sizeof gain);
  if(k==5)gain[1]-=256;
  memcpy(before,gain,sizeof gain);
  writes=reads=0;failRead=k==6?2:k==7?5:0;failAtGain=k==8?1:0;
  IOReturn e=syncStartupMain(&p,k==9,initial);
  assert((e==0)==(k<5||k==9));assert(writes==(k==0?2:(k==7||k==8)?1:0));assert(!memcmp(before,gain,sizeof gain));
 }
 puts("PASS 10 startup Main cases");
}
