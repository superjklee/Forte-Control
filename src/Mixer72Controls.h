// Recall non-destructive mute/solo and hidden levels only for the same
// attachment and exact hardware image. Recall never sends a SET.
-(void)remember72 {
 if(!mixValid||directMode<0)return;
 NSString *key=dimConnection();
 if(!key||attachmentID()!=directID)return;
 [NSUserDefaults.standardUserDefaults setObject:@[key,@(directMode),@(linkedMix[0]),@(linkedMix[1]),
   [NSData dataWithBytes:&mixState length:sizeof mixState]] forKey:@"Mixer72"];
}
-(BOOL)load72:(Matrix)m identity:(uint64_t)identity cache:(NSString **)cache {
 NSArray *a=[NSUserDefaults.standardUserDefaults arrayForKey:@"Mixer72"];
 *cache=a?@"invalid":@"missing";
 BOOL same=a.count==5&&[a[0] isEqual:dimConnection()];
 if(a.count==5&&!same)*cache=@"different-connection";
 if(same&&[a[4] isKindOfClass:NSData.class]&&
    [a[4] length]==sizeof(MixState)&&identity==attachmentID()){
  MixState prior;
  [a[4] getBytes:&prior length:sizeof prior];
  int mode=[a[1] intValue];
  if(mode>=0&&mode<=7&&mix72Valid(&prior.base)&&prior.mono<=3u){
   *cache=@"matrix-mismatch";
   Matrix signal=mix72Signal(&prior,mode);
   if(!memcmp(&m,&signal,sizeof m)){
    *cache=@"matched";
    mixState=prior;linkedMix[0]=[a[2] intValue]&7;linkedMix[1]=[a[3] intValue]&7;
    [self showDirect:mode connection:identity];return YES;
   }
  }
 }
 if(!mix72HasDAW(&m))return NO;
 mixState=(MixState){.base=m};
 linkedMix[0]=linkedMix[1]=0;
 int mode=mix72Mode(&m);
 // Give a disabled input a center or stereo starting point for its next ON.
 Matrix initial=d71Matrix(mode|3);
 for(int i=0;i<2;i++)if(!(mode&(1<<i)))
  memcpy(mixState.base.gain[4+i],initial.gain[4+i],sizeof m.gain[0]);
 [self showDirect:mode connection:identity];
 return YES;
}
-(void)commit72:(MixState)desired mode:(int)mode read:(BOOL)read {
 if(switching||!panel->online||(!read&&(![self canWriteMonitor]||mode<0||mode>7)))return;
 reloadMix=NO;switching=YES;[self displayMix];
 Matrix previous=matrix;
 uint64_t expected=directID;
 dispatch_async(queue,^{
  Matrix actual=previous;
  MixRead80 report={"device-unavailable",0,-1,-1};
  uint64_t identity=attachmentID();
  mixConnection=identity;
  IOReturn err=kIOReturnNoDevice;
  if(identity&&self->dev&&self->owned){
   if(read)err=fetchObserved80(self->dev,&actual,&report);
   else if(identity==expected){
    Matrix next=mix72Signal(&desired,mode);
    err=update72(self->dev,&actual,&next);
   }
  }
  mixConnection=0;
  BOOL lost=err==kIOUSBTransactionTimeout||err==kIOReturnNotResponding||err==kIOReturnTimeout||err==kIOReturnNoDevice;
  if(lost){self->owned=NO;[self disconnectPanel];}
  dispatch_async(dispatch_get_main_queue(),^{
   self->switching=NO;self->directPending=NO;
   self->mixValid=NO;self->blank81=0;
   NSString *cache=@"not-checked";
   if(!err){
    self->matrix=actual;
    if(read){
     BOOL interrupted=[[NSUserDefaults.standardUserDefaults stringForKey:@"PendingStereo81"] isEqual:dimConnection()];
     if(interrupted)cache=@"interrupted";
     else self->mixValid=[self load72:actual identity:identity cache:&cache];
     if(!self->mixValid&&standardSubset81(&actual)&&identity==attachmentID())self->blank81=identity;
    }
    else{
     self->mixState=desired;self->mixValid=YES;
     [self showDirect:mode connection:identity];[self remember72];
    }
   }else [self showDirect:D71Unknown connection:0];
   if(read)logMixer80(actual,report,err,self->mixValid,cache,identity);
   self->mixStatus.stringValue=err?@"Read failed · Check mix with ⌘R":@"Digital Monitor Mixer";
   if(lost)[self pauseForTimeout];
   [self displayMix];
   if(read&&!err&&!self->mixValid)[self directRequest:D71Unknown];
  });
 });
}
-(void)applyMixState:(MixState)desired read:(BOOL)read {
 [self commit72:desired mode:directMode read:read];
}
