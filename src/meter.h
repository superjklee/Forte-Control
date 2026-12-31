#include "usb.h"
#include <unistd.h>
#include <math.h>
#include <string.h>
enum {W=160,H=128,N=W*H};
typedef UInt16 Frame[N];
static const int channels[]={0,1,6,7,8,9};
static double db(UInt16 x){return x<16?-96:20*log10((x>>4)/4095.0);}
static void rect(Frame f,int x,int y,int w,int h,UInt16 color){
 for(int j=y;j<y+h;j++)for(int i=x;i<x+w;i++)f[N-1-j*W-i]=color;
}
static void label(Frame f,int x,int y,const char *str,int scale,UInt16 color){
 static const char keys[]="INM AHP0123456789-LRTESTCUDFOXYZW";
 static const UInt16 font[]={072227,057775,057555,0,025755,055755,065644,075557,026227,071747,071717,055711,074717,074757,071111,075757,075717,000700,044447,065655,072222,074747,074717,072222,071117,055557,065556,071711,075557,055255,055222,071247,055775};
 for(;*str;str++,x+=4*scale){
 const char *p=strchr(keys,*str);if(!p)continue;
 for(int i=0;i<15;i++)if(font[p-keys]&(1<<(14-i)))rect(f,x+(i%3)*scale,y+(i/3)*scale,scale,scale,color);
 }
}
static void render(Frame f,const UInt16 *s){
 memset(f,0,sizeof(Frame));
 for(int k=0;k<3;k++){
 int x=k*56;
 label(f,x+(k==1?7:15),4,k==0?"IN":k==1?"MAIN":"HP",2,0xffff);
 for(int l=0;l<2;l++){
 int a=x+3+21*l;
 double v=db(s[channels[k*2+l]]);
 for(int z=0;z<32;z++){
 double threshold=-60+60*z/31.;
 UInt16 c=z>=30?0xf986:z>=26?0xff40:0x07d6;
 rect(f,a,111-3*z,17,2,v>=threshold?c:0x21e7);
 }
 label(f,a+6,118,l?"R":"L",1,0xbdf7);
 }
 if(k<2){label(f,x+48,19,"0",1,0xad55);label(f,x+46,37,"12",1,0xad55);label(f,x+46,56,"24",1,0xad55);label(f,x+46,75,"36",1,0xad55);label(f,x+46,94,"48",1,0xad55);}
 }
}
static IOReturn displayRequest(Forte d,int op,void *p,int size){
 if(!((op==1&&size==1)||(op==3&&size==2)||(op==4&&size==512)))return kIOReturnBadArgument;
 IOUSBDevRequestTO r={0x21,3,op,0x3c00,size,p,0,300,500};
 IOReturn e=timedUSB(d,&r,"display");
 return e?e:r.wLenDone==size?0:kIOReturnUnderrun;
}
// 256 RGB565 pixels per transfer. Never send an unchanged span.
static IOReturn updateFrame(Forte d,Frame f,const UInt16 *previous){
 UInt8 on=1;
 int continuing=0;
 IOReturn e=previous?0:displayRequest(d,1,&on,1);
 for(int i=0;i<N&&!e;i+=256){
  if(previous&&!memcmp(previous+i,f+i,512)){continuing=0;continue;}
  UInt16 addr=i;
  if(!continuing)e=displayRequest(d,3,&addr,2);
  if(!e)e=displayRequest(d,4,f+i,512);
  if(e)fprintf(stderr,"Forte OLED offset=%d status=%08x\n",i,e);
  continuing=1;
#ifndef MOCK_FRAME
  // 2026.8: wider pacing between 512-byte OLED spans. The 2026.7 run
  // wedged the control endpoint (kIOUSBTransactionTimeout, then
  // kIOReturnNotResponding) after back-to-back span transfers.
  if(!e)usleep(2000);
#endif
 }
 return e;
}
static inline IOReturn showFrame(Forte d,Frame f){return updateFrame(d,f,NULL);}
// Visual sweep only. This never goes to a Core Audio stream.
static void displaySweep(UInt16 *levels,double elapsed){
 for(int i=0;i<6;i++){
  double phase=fmod(elapsed*1.25+1.000001-i/6.0,1.0);
  levels[channels[i]]=lrint(65535*pow(10.,-3.0*phase));
 }
}

// Resume a frozen frame between status reads. Each slice explicitly sets
// its address because other control traffic can move the device cursor.
static IOReturn sendSlice(Forte d,const UInt16 *frame,const UInt16 *previous,int *cursor){
 int budget=8,contiguous=0;
 if(!previous&&!*cursor){
  UInt8 on=1;
  IOReturn err=displayRequest(d,1,&on,1);
  if(err)return err;
 }
 for(;*cursor<N;*cursor+=256){
  UInt16 addr=*cursor;
  if(previous&&!memcmp(frame+addr,previous+addr,512)){contiguous=0;continue;}
  if(!budget--)break;
  IOReturn err=contiguous?0:displayRequest(d,3,&addr,2);
  if(!err)err=displayRequest(d,4,(void*)(frame+addr),512);
  if(err)return err;
  contiguous=1;
#ifndef MOCK_FRAME
  usleep(2000);
#endif
 }
 return 0;
}
