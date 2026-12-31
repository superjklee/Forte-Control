#pragma once
#include "mixer.h"
#include "input.h"

typedef struct {
 int16_t output[4];
 UInt8 input[2][6];
 MixState mix;
 UInt8 inputLink,links[2],dimMask,savedMask;
 int16_t saved[4];
} Preset;

static BOOL validPreset(const Preset *p){
 if(p->inputLink>1||p->links[0]>7||p->links[1]>7||p->dimMask>3||p->savedMask>3)return NO;
 for(int i=0;i<4;i++){
  if(p->saved[i]>0)return NO;
  if((p->savedMask&(1<<(i/2)))&&p->output[i]!=INT16_MIN)return NO;
 }
 for(int i=0;i<4;i++)if(p->output[i]>0)return NO;
 for(int i=0;i<2;i++){
  const UInt8 *v=p->input[i];
  if(v[0]>42||v[1]>2||v[2]>1||v[3]>1||v[4]>1||v[5]>1)return NO;
  if((p->mix.mute[i]|p->mix.solo[i])>63)return NO;
 }
 if(p->mix.mono>3)return NO;
 for(int i=0;i<6;i++){
  if(p->mix.base.route[i]<-1||p->mix.base.route[i]>5)return NO;
  for(int j=0;j<4;j++)if(p->mix.base.gain[i][j]>0)return NO;
 }
 return YES;
}

static NSData *encodePreset(Preset preset){
 if(!validPreset(&preset))return nil;
 return [NSPropertyListSerialization dataWithPropertyList:@{
  @"format":@"Forte Control 2026 preset 2",
  @"state":[NSData dataWithBytes:&preset length:sizeof preset]
 } format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil];
}

static BOOL decodePreset(NSData *data,Preset *preset){
 if(!data||data.length>65536)return NO;
 id file=[NSPropertyListSerialization propertyListWithData:data options:0 format:NULL error:nil];
 if(![file isKindOfClass:NSDictionary.class])return NO;
 BOOL old=[file[@"format"] isEqual:@"Forte Control 2026 preset 1"];
 if(!old&&![file[@"format"] isEqual:@"Forte Control 2026 preset 2"])return NO;
 NSData *body=file[@"state"];
 size_t length=old?offsetof(Preset,inputLink):sizeof *preset;
 if(![body isKindOfClass:NSData.class]||body.length!=length)return NO;
 memset(preset,0,sizeof *preset);
 [body getBytes:preset length:length];
 return validPreset(preset);
}

static IOReturn restorePresetValues(Forte d,const Preset *preset,Outputs *output,Matrix *matrix){
 if(!validPreset(preset))return kIOReturnBadArgument;
 UInt16 status[18];
 IOReturn err=statusForte(d,status);
 if(err)return err;
 for(int ch=0;ch<2;ch++){
  if(inputValue(status,ch,PHANTOM)!=0||preset->input[ch][PHANTOM-GAIN])return kIOReturnNotPermitted;
  for(int control=GAIN;control<=PAD;control++)
   if(inputValue(status,ch,control)<0)return kIOReturnNotReady;
 }
 Matrix actual;
 err=readMatrix(d,&actual);
 if(err)return err;
 if(!gainSelector)return kIOReturnNotPermitted;
 if(memcmp(actual.route,preset->mix.base.route,sizeof actual.route))return kIOReturnNotReady;
 Matrix target=audibleMix(&preset->mix);
 for(int i=0;i<6;i++)
  if(actual.route[i]<0&&memcmp(actual.gain[i],target.gain[i],sizeof actual.gain[i]))
   return kIOReturnNotReady;
 int16_t levels[4];
 err=readAll(d,levels);
 if(err)return err;
 if(memcmp(levels,output->raw,sizeof levels))return kIOReturnNotReady;
 // After the first write, any failure requires a fresh device read.
 output->known=0;
 for(int i=0;i<4;i++){
  int16_t silence=INT16_MIN;
  if(levels[i]!=silence&&(err=gainTransfer(d,i+1,&silence,1)))return err;
 }
 err=readAll(d,levels);
 if(err)return err;
 for(int i=0;i<4;i++)if(levels[i]!=INT16_MIN)return kIOReturnIOError;
 for(int ch=0;ch<2;ch++)for(int control=GAIN;control<=PAD;control++){
  if(control==PHANTOM)continue;
  int previous=inputValue(status,ch,control),value=preset->input[ch][control-GAIN];
  if(previous!=value&&(err=setInput(d,ch,control,previous,value,status)))return err;
 }
 err=applyMix(d,&actual,&target);
 if(err)return err;
 for(int i=0;i<4;i++){
  int16_t value=preset->output[i];
  if(value!=INT16_MIN&&(err=gainTransfer(d,i+1,&value,1)))return err;
 }
 err=readAll(d,output->raw);
 if(err)return err;
 if(memcmp(output->raw,preset->output,sizeof output->raw))return kIOReturnIOError;
 output->savedMask=preset->savedMask;output->dimMask=preset->dimMask;
 memcpy(output->saved,preset->saved,sizeof output->saved);
 output->known=1;
 *matrix=actual;
 return 0;
}

static IOReturn restorePreset(Forte d,const Preset *preset,Outputs *output,Matrix *matrix){
 if(!output->known)return kIOReturnNotReady;
 IOReturn err=restorePresetValues(d,preset,output,matrix);
 if(!err||output->known)return err;
 // A failed write may have left a single channel audible. Never retry
 // a level increase or send more requests to an unresponsive endpoint.
 if(err==kIOReturnNoDevice||err==kIOReturnNotResponding||
    err==kIOReturnTimeout||err==kIOUSBTransactionTimeout)return err;
 for(int i=0;i<4;i++){
  int16_t silence=INT16_MIN;
  IOReturn muteError=gainTransfer(d,i+1,&silence,1);
  if(muteError)return muteError;
 }
 return err;
}
