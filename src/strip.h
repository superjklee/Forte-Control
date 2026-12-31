#pragma once
// Output strip on the physical display. Keep the three live meter pairs above it.
static void outputStrip(Frame f,Outputs o){
 rect(f,0,114,160,14,0);
 for(int pair=0;pair<2;pair++){
  int x=pair*81;
  int a=o.raw[pair*2],b=o.raw[pair*2+1];
  int v=a>b?a:b;
  UInt16 accent=pair==0?0x47d8:0xff4b;
  UInt16 ink=o.pair==pair?accent:0xad55;
  if(o.pair==pair)rect(f,x,114,79,1,ink);
  label(f,x+2,118,pair==0?"MAIN":"HP",1,ink);
  char number[12];
  snprintf(number,sizeof number,"%d",(int)round(v/256.0));
  label(f,x+26,117,number,2,ink);
  rect(f,x+61,118,16,5,0x21e7);
  int width=16+(v/256)/4;
  if(width>0&&width<=16)rect(f,x+61,118,width,5,ink);
 }
}
