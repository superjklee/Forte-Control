#pragma once
#include <fcntl.h>
#include <sys/stat.h>
static dispatch_queue_t mixerLogQueue80(void){
 static dispatch_queue_t q;
 static dispatch_once_t once;
 dispatch_once(&once,^{q=dispatch_queue_create("local.forte.mixer-log",dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL,QOS_CLASS_UTILITY,0));});
 return q;
}
static void logMixer80(Matrix m,MixRead80 report,IOReturn error,BOOL accepted,NSString *cache,uint64_t identity){
#ifdef FORTE_TEST
 const char *testPath=getenv("FORTE_TEST_LOG80");
 if(!testPath)return;
 NSString *dir=@(testPath);
#else
 NSString *dir=[NSHomeDirectory() stringByAppendingPathComponent:@"Library/Logs/Forte Control"];
#endif
 NSDate *time=[NSDate date];
 dispatch_async(mixerLogQueue80(),^{@autoreleasepool{
  NSMutableDictionary *rows=[NSMutableDictionary dictionary];
  int silent=0;
  for(int i=0;i<4;i++){
   NSMutableArray *raw=[NSMutableArray array],*dbs=[NSMutableArray array];
   for(int b=0;b<4;b++){
    if(4*i+b>=report.dawCount){[raw addObject:NSNull.null];[dbs addObject:NSNull.null];continue;}
    int v=m.gain[i][b];[raw addObject:@(v)];
    if(v==INT16_MIN){silent++;[dbs addObject:@"-inf"];}
    else [dbs addObject:@(v/256.)];
   }
   rows[[NSString stringWithFormat:@"DAW%d",i+1]]=@{@"raw":raw,@"dB":dbs};
  }
  NSString *reason=error?@(report.stage):[cache isEqual:@"interrupted"]?@"stereo-interrupted":!accepted?@"all-daw-silent-no-matching-cache":
    [cache isEqual:@"matched"]?@"restored":@"daw-gain-present";
  NSDictionary *entry=@{@"utc":[[NSISO8601DateFormatter new] stringFromDate:time],@"build":@81,
   @"attachment":@(identity),@"locked":@(!accepted),@"reason":reason,@"cache":cache,
   @"status":[NSString stringWithFormat:@"0x%08x",(unsigned)error],
   @"slotIndex":@(report.slot),@"busIndex":@(report.bus),@"read":@(report.dawCount),@"silent":@(silent),
   @"columns":@[@"speaker-L",@"speaker-R",@"headphone-L",@"headphone-R"],@"gains":rows};
  NSError *err=nil;
  NSMutableData *data=[[NSJSONSerialization dataWithJSONObject:entry options:NSJSONWritingSortedKeys error:&err] mutableCopy];
  if(!data||![NSFileManager.defaultManager createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:&err]){
   NSLog(@"Mixer diagnostic: %@",err);return;
  }
  [data appendBytes:"\n" length:1];
  NSString *path=[dir stringByAppendingPathComponent:@"mixer-81.jsonl"];
  const char *file=path.fileSystemRepresentation;
  struct stat st;
  if(!lstat(file,&st)&&S_ISREG(st.st_mode)&&st.st_size>=2097152){
   NSString *backup=[path stringByAppendingString:@".1"];
   if(rename(file,backup.fileSystemRepresentation)){NSLog(@"Mixer log rotation failed: %d",errno);return;}
  }
  int fd=open(file,O_WRONLY|O_CREAT|O_APPEND|O_NOFOLLOW|O_CLOEXEC,0600);
  if(fd<0){NSLog(@"Mixer log open failed: %d",errno);return;}
  if(write(fd,data.bytes,data.length)!=(ssize_t)data.length)NSLog(@"Mixer log write incomplete");
  close(fd);
 }});
}
