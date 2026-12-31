#define main suiteMain
#include "volume_checks.c"
#undef main
int main(){
 IOUSBDeviceInterface500 driver={.DeviceRequestTO=mock},*p=&driver;
 Outputs o={.known=1};Dial dial={0};UInt16 s[18]={0};int step;
 for(int j=0;j<4;j++)gain[j]=o.raw[j]=-10240;
 double times[]={0,.076,.151,.176,.227,.252,.276,.327,.47};
 int movement[]={-1,-1,-1,-2,-3,-1,-1,-4,0};
 s[11]=4;
 for(int i=0;i<9;i++){
  s[10]=(UInt8)movement[i];
  assert(!processDial(&p,&o,&dial,s,100+times[i],&step));s[11]=0;
 }
 assert(o.turns==2&&reads+writes==12&&gain[2]==-12032&&gain[3]==-12032&&gain[0]==-10240&&gain[1]==-10240);
 printf("PASS: recorded HP burst -40 to -47 dB in %d commits, %d transfers\n",o.turns,reads+writes);
 s[10]=4;assert(!processDial(&p,&o,&dial,s,100.49,&step)&&!step);
 s[10]=0;s[11]=8;assert(!processDial(&p,&o,&dial,s,100.5,&step)&&!step);
 assert(!processDial(&p,&o,&dial,s,101,&step)&&!step);
 assert(gain[0]==-10240&&gain[2]==-12032);
 puts("PASS: queued motion cancelled on selection change");
 return 0;
}
