// Main thread owns the display. All I/O goes through the existing USB queue.
-(void)showDirect:(int)mode connection:(uint64_t)identity {
 directMode=mode;directID=identity;
 inputLink.state=mode>=0&&(mode&D71Link);
 inputLink.enabled=panel->online&&mode>=0;
 for(int i=0;i<2;i++){
  directButton[i].state=mode>=0&&(mode&(1<<i));
  directButton[i].enabled=panel->online&&mode>=0;
 }
 [panel requestRedraw];
}
-(void)directRequest:(int)next {
 if(switching||!panel->online)return;
 if(mixValid&&next>=0&&directMode>=0){
  MixState desired=mixState;
  if((next^directMode)&D71Link)mix72Link(&desired,directMode,next);
  knobQueue[0]=knobQueue[1]=0;
  directPending=YES;
  [self commit72:desired mode:next read:NO];return;
 }
 BOOL read=next==D71Unknown;
 int prior=directMode;
 uint64_t expected=directID;
 if(!read&&(!expected||(prior<0&&!(prior==D71Blank&&next==0))))return;
 switching=YES;directPending=YES;
 knobQueue[0]=knobQueue[1]=0;
 [panel requestRedraw];
 dispatch_async(queue,^{
  uint64_t identity=attachmentID();
  D71Bus bus={self->dev,identity,0};
  Matrix raw;
  int result=D71Unknown;
  if(bus.device&&identity&&self->owned){
   if(read){
    if(!d71Read(d71USB,&bus,&raw)){
     result=d71Decode(&raw);
     if(result==D71Blank&&expected==identity&&(prior==0||prior==4))result=prior;
    }
   }else if(expected==identity&&d71Change(d71USB,&bus,prior,next))result=next;
  }
  BOOL lost=bus.error==kIOUSBTransactionTimeout||bus.error==kIOReturnTimeout||
            bus.error==kIOReturnNotResponding||bus.error==kIOReturnNoDevice;
  if(lost){self->owned=NO;[self disconnectPanel];}
  dispatch_async(dispatch_get_main_queue(),^{
   self->switching=NO;self->directPending=NO;
   BOOL knownDirect=self->panel->online&&!lost&&result>=0;
   if(!knownDirect)self->mixValid=NO;
   else if(self->mixValid){
    Matrix m=d71Matrix(result);
    for(int s=4;s<6;s++)for(int b=0;b<4;b++)
     self->mixState.base.gain[s][b]=self->matrix.gain[s][b]=m.gain[s][b];
   }
   [self showDirect:self->panel->online?result:D71Unknown connection:identity];
   if(lost)[self pauseForTimeout];
   [self displayMix];
   [self->panel requestRedraw];
  });
 });
}
-(void)directClick:(NSButton*)sender {
 int mode=directMode;
 [self showDirect:mode connection:directID];
 if(mode>=0)[self directRequest:mode^(1<<sender.tag)];
}
-(void)toggleLink:(NSButton*)sender {
 int mode=directMode;
 [self showDirect:mode connection:directID];
 if(mode>=0)[self directRequest:mode^D71Link];
}
