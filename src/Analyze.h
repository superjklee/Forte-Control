#pragma once
#import <Foundation/Foundation.h>
#import <AudioToolbox/AudioToolbox.h>
#include <stdatomic.h>
#include "AnalyzerDSP.h"
#import <AVFoundation/AVFoundation.h>
#ifndef FORTE_TEST
#include "rate.h"
#endif

// One HAL producer, one serial consumer. A full ring drops the incoming slice.
enum { SliceFrames=4096, SliceCount=64 };
typedef struct { UInt32 count; float stereo[SliceFrames*2]; } InputSlice;
typedef struct {
 _Atomic unsigned head,tail;
 InputSlice slots[SliceCount],discard;
 AudioUnit unit;
 double rate;
 _Atomic bool overflow;
} InputRing;

static InputSlice *reserveInput(InputRing *r){
 unsigned head=atomic_load_explicit(&r->head,memory_order_relaxed);
 if(head-atomic_load_explicit(&r->tail,memory_order_acquire)>=SliceCount)return &r->discard;
 return &r->slots[head%SliceCount];
}
static void publishInput(InputRing *r,InputSlice *s,UInt32 n){
 if(s==&r->discard){atomic_store(&r->overflow,true);return;}
 s->count=n;
 atomic_fetch_add_explicit(&r->head,1,memory_order_release);
}
static BOOL consumeInput(InputRing *r,Processor *p){
 unsigned tail=atomic_load_explicit(&r->tail,memory_order_relaxed);
 unsigned end=atomic_load_explicit(&r->head,memory_order_acquire);
 if(atomic_exchange(&r->overflow,false)){
  resetProcessor(p,p->options,r->rate);
  atomic_store(&r->tail,end);
  return NO;
 }
 if(end==tail)return NO;
 while(tail!=end){
  InputSlice *s=&r->slots[tail++%SliceCount];
  feedProcessor(p,s->stereo,s->count);
 }
 atomic_store_explicit(&r->tail,end,memory_order_release);
 return YES;
}

#ifdef FORTE_TEST
static BOOL mockGranted,mockStartFails;
static AudioDeviceID mockDevice;
static int mockStarts,mockStops;
static int mockRequests;
static AVAuthorizationStatus mockPermission=AVAuthorizationStatusDenied;
static AVAuthorizationStatus microphoneStatus(void){return mockGranted?AVAuthorizationStatusAuthorized:mockPermission;}
static void requestMicrophone(void){mockRequests++;}
static AudioDeviceID inputDevice(void){return mockDevice;}
static BOOL startInput(InputRing *r,AudioDeviceID device){r->rate=48000;mockStarts++;return !mockStartFails;}
static void stopInput(InputRing *r){mockStops++;}
#else
static AVAuthorizationStatus microphoneStatus(void){
 return [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio];
}
static void requestMicrophone(void){
 // Only the visible analysis worker polls and starts input after the decision.
 [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL granted){}];
}
static AudioDeviceID inputDevice(void){return forteAudioDevice();}
static OSStatus receiveInput(void *ctx,AudioUnitRenderActionFlags *flags,
 const AudioTimeStamp *time,UInt32 bus,UInt32 frames,AudioBufferList *unused){
 InputRing *r=ctx;
 if(!frames||frames>SliceFrames)return kAudioUnitErr_TooManyFramesToProcess;
 InputSlice *s=reserveInput(r);
 AudioBufferList data={1,{{2,frames*8,s->stereo}}};
 OSStatus err=AudioUnitRender(r->unit,flags,time,1,frames,&data);
 if(!err){
  if(*flags & kAudioUnitRenderAction_OutputIsSilence)memset(s->stereo,0,frames*8);
  publishInput(r,s,MIN(frames,data.mBuffers[0].mDataByteSize/8));
 }
 return err;
}
static void stopInput(InputRing *r){
 if(!r->unit)return;
 AudioOutputUnitStop(r->unit);
 AudioUnitUninitialize(r->unit);
 AudioComponentInstanceDispose(r->unit);
 r->unit=NULL;
}
static BOOL startInput(InputRing *r,AudioDeviceID device){
 AudioComponentDescription desc={kAudioUnitType_Output,kAudioUnitSubType_HALOutput,kAudioUnitManufacturer_Apple,0,0};
 AudioComponent component=AudioComponentFindNext(NULL,&desc);
 if(!component||AudioComponentInstanceNew(component,&r->unit))return NO;
 AudioUnit u=r->unit;
 UInt32 on=1,off=0,maxFrames=SliceFrames;
 AudioStreamBasicDescription format={.mSampleRate=currentRate(device),.mFormatID=kAudioFormatLinearPCM,
  .mFormatFlags=kAudioFormatFlagsNativeFloatPacked,.mBytesPerPacket=8,.mFramesPerPacket=1,
  .mBytesPerFrame=8,.mChannelsPerFrame=2,.mBitsPerChannel=32};
 r->rate=format.mSampleRate;
 AURenderCallbackStruct callback={receiveInput,r};
 // Only configure this private audio unit. Never change device or system properties.
 if(format.mSampleRate<=0 ||
    AudioUnitSetProperty(u,kAudioOutputUnitProperty_EnableIO,kAudioUnitScope_Input,1,&on,sizeof on)||
    AudioUnitSetProperty(u,kAudioOutputUnitProperty_EnableIO,kAudioUnitScope_Output,0,&off,sizeof off)||
    AudioUnitSetProperty(u,kAudioOutputUnitProperty_CurrentDevice,kAudioUnitScope_Global,0,&device,sizeof device)||
    AudioUnitSetProperty(u,kAudioUnitProperty_MaximumFramesPerSlice,kAudioUnitScope_Global,0,&maxFrames,sizeof maxFrames)||
    AudioUnitSetProperty(u,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Output,1,&format,sizeof format)||
    AudioUnitSetProperty(u,kAudioOutputUnitProperty_SetInputCallback,kAudioUnitScope_Global,0,&callback,sizeof callback)||
    AudioUnitInitialize(u)||AudioOutputUnitStart(u)){
  stopInput(r);return NO;
 }
 return YES;
}
#endif

#include "MacOutput.h"
@interface ForteAnalysis : NSObject {
 @public InputRing ring;
 @private dispatch_queue_t worker;
 dispatch_source_t timer;
 AudioDeviceID active;
 OutputTap tap;
 BOOL attempted,requestedMicrophone;
 NSString *status;
 void (^report)(NSString *);
 Processor dsp;
 void (^deliver)(AnalysisReading);
 _Atomic bool pendingReading;
 unsigned ticks,quiet;
 NSUInteger generation;
}
-(void)setVisible:(BOOL)visible report:(void (^)(NSString *))callback;
-(void)configure:(AnalysisOptions)options receive:(void (^)(AnalysisReading))callback;
-(void)shutdown;
@end
@implementation ForteAnalysis
-(instancetype)init {
 if((self=[super init]))worker=dispatch_queue_create("local.forte.analysis",DISPATCH_QUEUE_SERIAL);
 return self;
}
-(void)configure:(AnalysisOptions)options receive:(void (^)(AnalysisReading))callback {
 NSUInteger token=generation;
 dispatch_async(worker,^{
  AnalysisOptions old=self->dsp.options;
  if((old.source==3)!=(options.source==3)||old.macEnabled!=options.macEnabled){
   [self closeInput];self->ticks=0;self->attempted=NO;
  }
  resetProcessor(&self->dsp,options,self->ring.rate);
  __weak ForteAnalysis *weakSelf=self;
  self->deliver=^(AnalysisReading value){
   ForteAnalysis *owner=weakSelf;
   if(!owner||atomic_exchange(&owner->pendingReading,true))return;
   dispatch_async(dispatch_get_main_queue(),^{
    atomic_store(&owner->pendingReading,false);
    if(owner->generation==token)callback(value);
   });
  };
 });
}
-(void)closeInput {
 if(tap.started)releaseTap(&tap);
 else if(active)stopInput(&ring);
 active=0;
 atomic_store(&ring.tail,atomic_load(&ring.head));
}
-(void)showStatus:(NSString *)message {
 if([message isEqual:status])return;
 status=message;
 if(report)report(message);
}
-(void)pollInput {
 if(dsp.options.source==3){
  if(!dsp.options.macEnabled){[self showStatus:@"Select Mac Out to capture audio"];return;}
  if(!active){
   if(attempted)return;
   attempted=YES;
   if(!startTap(&tap,&ring)){
    [self showStatus:@"Check system audio access · 14.2+ · Tap Out to retry"];return;
   }
   active=tap.device;quiet=0;
   atomic_store(&ring.overflow,false);
   resetProcessor(&dsp,dsp.options,ring.rate);
   [self showStatus:@"Waiting for Mac output"];
  }
 }else if(ticks++%25==0){
  AVAuthorizationStatus permission=microphoneStatus();
  BOOL allowed=permission==AVAuthorizationStatusAuthorized;
  AudioDeviceID device=allowed?inputDevice():0;
  if(active!=device)[self closeInput];
  if(permission==AVAuthorizationStatusNotDetermined){
   if(!requestedMicrophone){requestedMicrophone=YES;requestMicrophone();}
   [self showStatus:@"Waiting for microphone access"];return;
  }
  if(!allowed){
   [self showStatus:permission==AVAuthorizationStatusDenied?@"Microphone access denied":@"Microphone access restricted"];return;
  }
  if(!device){[self showStatus:@"Forte input unavailable"];return;}
  if(!active){
   if(!startInput(&ring,device)){[self showStatus:@"Unable to start Forte input"];return;}
   active=device;quiet=0;
   atomic_store(&ring.overflow,false);
   resetProcessor(&dsp,dsp.options,ring.rate);
   [self showStatus:@"Waiting for input"];
  }
 }
 if(!active)return;
 if(consumeInput(&ring,&dsp)){
  quiet=0;[self showStatus:@"Receiving audio"];
  if(deliver)deliver(readProcessor(&dsp));
 }else if(++quiet==25){
  resetProcessor(&dsp,dsp.options,ring.rate);
  [self showStatus:tap.started?@"No Mac audio · Check access and select Mac Out":@"Waiting for input"];
 }
}
-(void)stopWorker {
 if(timer){dispatch_source_cancel(timer);timer=nil;}
 [self closeInput];attempted=NO;dsp.options.macEnabled=false;deliver=nil;report=nil;status=nil;
}
-(void)setVisible:(BOOL)visible report:(void (^)(NSString *))callback {
 // Main thread invalidates queued UI deliveries immediately, even on rapid re-entry.
 NSUInteger token=++generation;
 dispatch_async(worker,^{
  [self stopWorker];
  if(!visible)return;
  __weak ForteAnalysis *weakSelf=self;
  self->report=^(NSString *message){
   dispatch_async(dispatch_get_main_queue(),^{
    ForteAnalysis *owner=weakSelf;
    if(owner && owner->generation==token && callback)callback(message);
   });
  };
  self->ticks=0;
  self->timer=dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER,0,0,self->worker);
  dispatch_source_set_timer(self->timer,DISPATCH_TIME_NOW,40*NSEC_PER_MSEC,2*NSEC_PER_MSEC);
  dispatch_source_set_event_handler(self->timer,^{[weakSelf pollInput];});
  dispatch_resume(self->timer);
 });
}
-(void)shutdown {
 ++generation;
 dispatch_sync(worker,^{[self stopWorker];});
}
@end
