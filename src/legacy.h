#pragma once
#include "preset.h"

static NSXMLElement *legacyNode(NSXMLElement *parent,NSString *name){
 NSArray *nodes=[parent elementsForName:name];
 return nodes.count==1?nodes.firstObject:nil;
}
static BOOL legacyPair(NSXMLElement *parent,NSString *name,double values[2]){
 NSString *text=legacyNode(parent,name).stringValue;
 if(!text)return NO;
 NSScanner *scan=[NSScanner scannerWithString:text];
 scan.locale=[NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
 return [scan scanDouble:&values[0]]&&[scan scanDouble:&values[1]]&&
  scan.isAtEnd&&isfinite(values[0])&&isfinite(values[1]);
}
static BOOL legacyUnity(NSXMLElement *node){
 return [[node attributeForName:@"g"].stringValue isEqual:@"0.775137"]&&
  [[node attributeForName:@"p"].stringValue isEqual:@"0.500000"]&&
  [[node attributeForName:@"b"].stringValue isEqual:@"0.500000"]&&
  [[node attributeForName:@"s"].stringValue isEqual:@"0"]&&
  [[node attributeForName:@"m"].stringValue isEqual:@"0"];
}
static BOOL decodeLegacy(NSData *data,Preset *preset){
 if(!data.length||data.length>65536)return NO;
 NSString *xml=[[NSString alloc]initWithData:data encoding:NSUTF8StringEncoding];
 if(!xml||[xml containsString:@"<!DOCTYPE"]||[xml containsString:@"<!ENTITY"])return NO;
 NSXMLDocument *doc=[[NSXMLDocument alloc]initWithXMLString:xml options:NSXMLNodeLoadExternalEntitiesNever error:nil];
 NSXMLElement *root=doc.rootElement;
 if(![root.name isEqual:@"USBForteSnapshot"]||![[root attributeForName:@"version"].stringValue isEqual:@"2"])return NO;
 NSXMLElement *custom=legacyNode(root,@"USBForteCustom");
 NSXMLElement *mix=legacyNode(root,@"USBForteMixer");
 NSArray *routes=[legacyNode(legacyNode(root,@"USBForteRouter"),@"xpoints") elementsForName:@"xp"];
 NSArray *expected=@[@"0 0 3 0",@"0 1 3 1",@"5 0 0 0",@"5 1 0 1",@"5 2 0 2",@"5 3 0 3",
                     @"0 0 5 0",@"0 1 5 1",@"3 0 5 2",@"3 1 5 3",@"3 2 5 4",@"3 3 5 5"];
 if(routes.count!=expected.count)return NO;
 for(int i=0;i<routes.count;i++)if(![routes[i] stringValue]||![[routes[i] stringValue] isEqual:expected[i]])return NO;
 NSArray *buses=[legacyNode(mix,@"mixes") elementsForName:@"mix"];
 if(buses.count!=4)return NO;
 for(int i=0;i<4;i++){
  NSXMLElement *bus=buses[i];
  if(![[bus attributeForName:@"m"].stringValue isEqual:[NSString stringWithFormat:@"%d",i]]||
     ![[bus attributeForName:@"gain"].stringValue isEqual:@"0.775137"]||
     ![[bus attributeForName:@"mute"].stringValue isEqual:@"0"])return NO;
  NSArray *channels=[legacyNode(bus,@"chans") elementsForName:@"chan"];
  if(channels.count!=6)return NO;
  for(int j=0;j<6;j++){
   NSXMLElement *channel=channels[j];
   if(!legacyUnity(channel)||![[channel attributeForName:@"c"].stringValue isEqual:[NSString stringWithFormat:@"%d",j]])return NO;
  }
 }
 Preset parsed={0};
 NSString *link=[legacyNode(custom,@"ilnk").stringValue stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
 if(![link isEqual:@"0"]&&![link isEqual:@"1"])return NO;
 parsed.inputLink=link.intValue;
 NSArray *labels=@[@"igain",@"isrc",@"ihpf",@"iphs",@"ipad",@"ogain",@"omute",@"odim",@"omon"];
 int controls[]={GAIN,SOURCE,HPF,PHASE,PAD};
 for(int i=0;i<9;i++){
  double values[2];
  if(!legacyPair(custom,labels[i],values))return NO;
  for(int j=0;j<2;j++){
   double v=values[j];
   if(i==5){
    if(v>0||v< -128)return NO;
    parsed.output[j*2]=parsed.output[j*2+1]=(int16_t)lrint(v*256);
   }else{
    if(v<0||v>42||floor(v)!=v||(i>=6&&v>1))return NO;
    if(i<5)parsed.input[j][controls[i]-GAIN]=(UInt8)v;
    if(i==6&&v){
     parsed.savedMask|=1<<j;
     parsed.saved[j*2]=parsed.saved[j*2+1]=parsed.output[j*2];
     parsed.output[j*2]=parsed.output[j*2+1]=INT16_MIN;
    }
    if(i==7&&v){
     parsed.dimMask|=1<<j;
     int16_t *level=parsed.savedMask&(1<<j)?parsed.saved:parsed.output;
     if(level[j*2]<=INT16_MIN+3072)return NO;
     level[j*2]=level[j*2+1]=level[j*2]-3072;
    }
    if(i==8&&v)parsed.mix.mono|=1u<<j;
   }
  }
 }
 for(int i=0;i<6;i++){
  parsed.mix.base.route[i]=i;
  for(int j=0;j<4;j++)parsed.mix.base.gain[i][j]=i%2==j%2?0:INT16_MIN;
 }
 if(!validPreset(&parsed))return NO;
 *preset=parsed;
 return YES;
}
