#pragma once
// A private, input-only aggregate. Never change the default output or mute the tap.
typedef struct {
 AudioObjectID tap;
 AudioDeviceID device;
 AudioDeviceIOProcID proc;
 OSStatus (*destroyTap)(AudioObjectID);
 bool started;
} OutputTap;
static OSStatus copyOutput(AudioDeviceID device,const AudioTimeStamp *now,
 const AudioBufferList *input,const AudioTimeStamp *inTime,AudioBufferList *output,
 const AudioTimeStamp *outTime,void *context){
 if(!input || !input->mNumberBuffers)return noErr;
 const AudioBuffer *a=input->mBuffers;
 bool split=input->mNumberBuffers==2&&a[0].mNumberChannels==1&&a[1].mNumberChannels==1;
 if(!split && !(input->mNumberBuffers==1&&a->mNumberChannels==2))return noErr;
 if(!a->mData||(split&&!a[1].mData))return noErr;
 unsigned frames=split?MIN(a[0].mDataByteSize,a[1].mDataByteSize)/4:a->mDataByteSize/8;
 InputRing *r=context;
 for(unsigned start=0;start<frames;start+=SliceFrames){
  unsigned n=MIN(frames-start,SliceFrames);
  InputSlice *s=reserveInput(r);
  if(s==&r->discard){atomic_store(&r->overflow,true);break;}
  if(split){
   for(int c=0;c<2;c++){
    const float *x=a[c].mData;
    for(unsigned i=0;i<n;i++)s->stereo[2*i+c]=x[start+i];
   }
  }else memcpy(s->stereo,(const float *)a->mData+2*start,8*n);
  publishInput(r,s,n);
 }
 return noErr;
}

#ifdef FORTE_TEST
static int testFailStage,testResources,testTapAttempts;
static BOOL makeTap(OutputTap *t){
 testTapAttempts++;
 if(testFailStage==1)return NO;
 t->tap=10;testResources++;return YES;
}
static BOOL makeAggregate(OutputTap *t,InputRing *r){
 if(testFailStage==2)return NO;
 t->device=20;testResources++;r->rate=48000;return YES;
}
static BOOL makeProc(OutputTap *t,InputRing *r){
 if(testFailStage==3)return NO;
 t->proc=copyOutput;testResources++;return YES;
}
static BOOL runTap(OutputTap *t){return testFailStage!=4;}
static void releaseTap(OutputTap *t){
 testResources-=!!t->proc+!!t->device+!!t->tap;
 *t=(OutputTap){0};
}
#else
#include <dlfcn.h>
// Public macOS 14.2 selectors, resolved at runtime for the 13.3 build SDK.
@protocol ForteTapDescription
-(instancetype)initStereoGlobalTapButExcludeProcesses:(NSArray<NSNumber *> *)processes;
-(void)setPrivate:(BOOL)flag;
-(void)setName:(NSString *)name;
-(void)setMuteBehavior:(NSInteger)behavior;
-(NSUUID *)UUID;
@end
static BOOL makeTap(OutputTap *t){
 if(@available(macOS 14.2,*)){
  Class cls=NSClassFromString(@"CATapDescription");
  OSStatus (*create)(id,AudioObjectID *)=dlsym(RTLD_DEFAULT,"AudioHardwareCreateProcessTap");
  t->destroyTap=dlsym(RTLD_DEFAULT,"AudioHardwareDestroyProcessTap");
  if(!cls||!create||!t->destroyTap||![cls instancesRespondToSelector:@selector(initStereoGlobalTapButExcludeProcesses:)])return NO;
  id<ForteTapDescription> desc=[(id<ForteTapDescription>)[cls alloc] initStereoGlobalTapButExcludeProcesses:@[]];
  if(!desc)return NO;
  [desc setPrivate:YES];[desc setName:@"Forte Analyze"];[desc setMuteBehavior:0];
  return create(desc,&t->tap)==noErr && t->tap;
 }
 return NO;
}
static BOOL makeAggregate(OutputTap *t,InputRing *r){
 // kAudioTapPropertyUID = 'tuid'. Use the UID assigned by HAL.
 AudioObjectPropertyAddress uidKey={'tuid',kAudioObjectPropertyScopeGlobal,0};
 CFStringRef uid=NULL;UInt32 size=sizeof uid;
 if(AudioObjectGetPropertyData(t->tap,&uidKey,0,NULL,&size,&uid)||!uid)return NO;
 NSDictionary *config=@{@"name":@"Forte Analyze",@"uid":NSUUID.UUID.UUIDString,
   @"private":@YES,@"stacked":@NO,@"tapautostart":@YES,
   @"taps":@[@{@"uid":CFBridgingRelease(uid),@"drift":@YES}]};
 if(AudioHardwareCreateAggregateDevice((__bridge CFDictionaryRef)config,&t->device)||!t->device)return NO;
 AudioObjectPropertyAddress key={kAudioDevicePropertyStreamFormat,kAudioObjectPropertyScopeInput,0};
 AudioStreamBasicDescription f={0};size=sizeof f;
 if(AudioObjectGetPropertyData(t->device,&key,0,NULL,&size,&f))return NO;
 if(f.mFormatID!=kAudioFormatLinearPCM||!(f.mFormatFlags&kAudioFormatFlagIsFloat)||
    f.mBitsPerChannel!=32||f.mChannelsPerFrame!=2||!(f.mSampleRate>0))return NO;
 r->rate=f.mSampleRate;
 return YES;
}
static BOOL makeProc(OutputTap *t,InputRing *r){
 return AudioDeviceCreateIOProcID(t->device,copyOutput,r,&t->proc)==noErr;
}
static BOOL runTap(OutputTap *t){return AudioDeviceStart(t->device,t->proc)==noErr;}
static void releaseTap(OutputTap *t){
 if(t->started)AudioDeviceStop(t->device,t->proc);
 if(t->proc)AudioDeviceDestroyIOProcID(t->device,t->proc);
 if(t->device)AudioHardwareDestroyAggregateDevice(t->device);
 if(t->tap)t->destroyTap(t->tap);
 *t=(OutputTap){0};
}
#endif

static BOOL startTap(OutputTap *t,InputRing *r){
 if(!makeTap(t)||!makeAggregate(t,r)||!makeProc(t,r)||!runTap(t)){
  releaseTap(t);return NO;
 }
 t->started=true;return YES;
}
