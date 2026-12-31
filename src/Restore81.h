// The user must choose stereo for this attachment. Never run from a read.
-(void)restoreStereo81:(uint64_t)identity {
 if(!identity||blank81!=identity||mixValid||switching||!panel->online||
    pendingMutes||identity!=attachmentID())return;
 NSString *key=dimConnection();
 if(!key||identity!=attachmentID())return;
 Matrix before=matrix;
 switching=YES;[self displayMix];[panel requestRedraw];
 dispatch_async(queue,^{
  Matrix actual=before;
  IOReturn error=kIOReturnNoDevice;
  if(self->owned&&self->dev&&identity==attachmentID()){
   mixConnection=identity;
   error=muted81(self->dev);
   if(!error){
    [NSUserDefaults.standardUserDefaults setObject:key forKey:@"PendingStereo81"];
    error=stereo81(self->dev,&actual);
   }
   mixConnection=0;
  }
  BOOL lost=error==kIOUSBTransactionTimeout||error==kIOReturnNotResponding||
            error==kIOReturnTimeout||error==kIOReturnNoDevice;
  if(lost){self->owned=NO;[self disconnectPanel];}
  dispatch_async(dispatch_get_main_queue(),^{
   self->switching=NO;self->blank81=0;self->mixValid=NO;
   if(!error&&identity==attachmentID()&&self->panel->online){
    NSUserDefaults *prefs=NSUserDefaults.standardUserDefaults;
    [prefs removeObjectForKey:@"PendingStereo81"];
    [prefs removeObjectForKey:@"Mixer72"];
    self->matrix=actual;
    NSString *cache=nil;
    self->mixValid=[self load72:actual identity:identity cache:&cache];
    [self remember72];
   }else{
    NSLog(@"Stereo setup stopped status=%08x attachment=%llu",error,identity);
    if(lost)[self pauseForTimeout];
    else [self showOutputNotice:@"Stereo stopped · Check mutes and press ⌘R"];
   }
   [self displayMix];[self->panel requestRedraw];
  });
 });
}
-(void)offerStereo81 {
 uint64_t identity=blank81;
 if(!identity||switching||mixValid||!panel->online)return;
 NSAlert *a=[NSAlert new];
 if(!panel->current.known||!muted(&panel->current,0)||!muted(&panel->current,1)){
  a.messageText=@"Mute both outputs first";
  a.informativeText=@"Stop playback. Mute Speakers and Headphones, then click the mixer message again.";
  [a runModal];return;
 }
 a.messageText=@"Set DAW 1–4 to standard stereo?";
 a.informativeText=@"This replaces all DAW levels, including any intentional silence. DAW 1 and 3 go left, 2 and 4 right at 0 dB on both outputs. Stop playback first. Both outputs stay muted. Direct levels are unchanged.";
 [a addButtonWithTitle:@"Cancel"];[a addButtonWithTitle:@"Set Stereo"];
 if([a runModal]==NSAlertSecondButtonReturn)[self restoreStereo81:identity];
}
