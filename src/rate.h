#pragma once
#import <CoreAudio/CoreAudio.h>

static AudioDeviceID forteAudioDevice(void){
 AudioObjectPropertyAddress a={kAudioHardwarePropertyDevices,kAudioObjectPropertyScopeGlobal,0};
 AudioDeviceID list[128],found=0;
 UInt32 bytes=sizeof list;
 if(AudioObjectGetPropertyData(kAudioObjectSystemObject,&a,0,NULL,&bytes,list))return 0;
 a.mSelector=kAudioObjectPropertyName;
 for(int i=0;i<bytes/sizeof(AudioDeviceID);i++){
  CFStringRef name=NULL;
  UInt32 size=sizeof name;
  if(AudioObjectGetPropertyData(list[i],&a,0,NULL,&size,&name)||!name)continue;
  BOOL match=CFEqual(name,CFSTR("Forte"));
  CFRelease(name);
  if(match){
   if(found)return 0;
   found=list[i];
  }
 }
 return found;
}

static Float64 currentRate(AudioDeviceID device){
 AudioObjectPropertyAddress a={kAudioDevicePropertyNominalSampleRate,kAudioObjectPropertyScopeGlobal,0};
 Float64 rate=0;
 UInt32 size=sizeof rate;
 if(!device||AudioObjectGetPropertyData(device,&a,0,NULL,&size,&rate))return 0;
 return rate;
}

static BOOL rateSupported(AudioDeviceID device,Float64 rate){
 AudioObjectPropertyAddress a={kAudioDevicePropertyAvailableNominalSampleRates,kAudioObjectPropertyScopeGlobal,0};
 AudioValueRange ranges[32];
 UInt32 size=sizeof ranges;
 if(!device||AudioObjectGetPropertyData(device,&a,0,NULL,&size,ranges))return NO;
 for(int i=0;i<size/sizeof(AudioValueRange);i++)
  if(rate>=ranges[i].mMinimum&&rate<=ranges[i].mMaximum)return YES;
 return NO;
}

static OSStatus changeRate(AudioDeviceID device,Float64 rate){
 if(!rateSupported(device,rate))return kAudioHardwareBadDeviceError;
 AudioObjectPropertyAddress a={kAudioDevicePropertyDeviceIsRunningSomewhere,kAudioObjectPropertyScopeGlobal,0};
 UInt32 running=0,size=sizeof running;
 OSStatus err=AudioObjectGetPropertyData(device,&a,0,NULL,&size,&running);
 if(err||running)return err?:kAudioHardwareIllegalOperationError;
 a.mSelector=kAudioDevicePropertyNominalSampleRate;
 err=AudioObjectSetPropertyData(device,&a,0,NULL,sizeof rate,&rate);
 if(err)return err;
 for(int i=0;i<15;i++){
  if(currentRate(device)==rate)return 0;
  usleep(50000);
 }
 return kAudioHardwareUnspecifiedError;
}
