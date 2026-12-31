// Original 746 × 410 coordinate system. Slots stay paired in hardware order.
// Reorder whole pairs only when the device actually reports the expected routes.
-(int)slotAt:(int)index {
 if(!mixValid)return (index+4)%6;
 for(int i=0;i<6;i++)if(matrix.route[i]!=i)return index;
 return (index+4)%6;
}
// The command lock affects clicks, not the availability of a valid input.
-(BOOL)lampAvailable:(int)channel index:(int)index {
 return panel->online&&panel->modes[channel]>=0&&inputValue(inputState,channel,HPF+index-2)>=0;
}
-(BOOL)editableMix {return panel->online&&mixValid&&!switching&&[self canWriteMonitor];}
-(NSString*)mixMessage {
 if(!panel->online)return panel->state?[panel->state stringByAppendingString:@" · Click to reconnect"]:@"Connecting USB";
 if(switching)return @"Checking device…";
 if(blank81&&!mixValid)return @"Mixer locked · Click to set DAW stereo";
 if(directMode==D71Blank)return @"Direct unknown · Mute both direct inputs to start";
 if(directMode<0)return @"Direct unavailable · Retry ⌘R";
 if(!mixValid&&directMode>=0)return @"Direct Monitor · Speakers + Headphones";
 if(!mixValid){
  if([mixStatus.stringValue containsString:@"DSP unverified"])return @"Direct controls ready · Mixer read only";
  if([mixStatus.stringValue hasPrefix:@"Read failed"])return @"Read failed · Locked · Retry ⌘R";
  return @"Read mixer from device  ⌘R";
 }
 return [self canWriteMonitor]?@"":@"Direct controls ready · Mixer read only";
}
// Only the bars consume interpolated dB. Labels, peak holds and clips use raw data.
-(double)barLevel:(int)n{
 return meterTimer?meterPaint[n]:db(panel->samples[n]);
}
-(void)stopMeterMotion{
 [meterTimer invalidate];meterTimer=nil;
}
-(BOOL)canMoveMeters{
 return panel->online&&!NSApp.hidden&&window.visible&&!window.miniaturized;
}
-(void)paintMeters:(NSTimer*)timer{
 if(![self canMoveMeters]){[self stopMeterMotion];return;}
 double now=NSProcessInfo.processInfo.systemUptime;
 unsigned changed=0;
 BOOL moving=NO;
 for(int n=0;n<10;n++){
  double value=meterAt(&meterMoves[n],now);
  if(value!=meterPaint[n])changed|=1u<<n;
  meterPaint[n]=value;
  if(value!=meterMoves[n].to)moving=YES;
 }
 if(!moving)[self stopMeterMotion];
 for(int i=0;i<2;i++){
  if(changed&(1u<<i))[panel setNeedsDisplayInRect:NSMakeRect(51+88*i,97,18,201)];
  if(changed&(3u<<(6+2*i)))[panel setNeedsDisplayInRect:NSMakeRect(571+96*i,56,42,208)];
 }
 if(analyzing||(!mixValid&&directMode<0))return;
 for(int i=0;i<6;i++){
  int src=mixValid?matrix.route[[self slotAt:i]]:[self slotAt:i];
  if(src<0||src>=6)continue;
  int n=src<4?src+2:src-4;
  if(changed&(1u<<n))[panel setNeedsDisplayInRect:NSMakeRect(225+107*(i/2)+52*(i%2),117,12,155)];
 }
}
-(void)moveMetersFrom:(const UInt16*)previous reset:(BOOL)reset{
 if(reset||![self canMoveMeters]){[self stopMeterMotion];return;}
 double now=NSProcessInfo.processInfo.systemUptime;
 BOOL moving=NO;
 for(int n=0;n<10;n++){
  double from=meterTimer?meterPaint[n]:db(previous[n]);
  double target=db(panel->samples[n]);
  if(n>=2&&n<6&&(analyzing||(!mixValid&&directMode<0)))from=target;
  meterMoves[n]=meterTransition(from,target,now);
  meterPaint[n]=meterMoves[n].from;
  if(meterMoves[n].duration>0)moving=YES;
 }
 if(!moving){[self stopMeterMotion];return;}
 if(!meterTimer){
  meterTimer=[NSTimer timerWithTimeInterval:1./16 target:self selector:@selector(paintMeters:) userInfo:nil repeats:YES];
  [NSRunLoop.mainRunLoop addTimer:meterTimer forMode:NSRunLoopCommonModes];
 }
}
// Damage includes the numeric labels. Each stereo output shares a peak and clip label.
-(void)invalidateMetersFrom:(const UInt16*)samples held:(const UInt16*)held clips:(const double*)clips {
 for(int i=0;i<2;i++){
  if(samples[i]!=panel->samples[i] || held[i]!=panel->held[i] || !!clips[i]!=!!panel->clipUntil[i])
   [panel setNeedsDisplayInRect:NSMakeRect(42+88*i,80,36,219)];
  for(int k=2+2*i;k<4+2*i;k++){
   int n=channels[k];
   if(samples[n]!=panel->samples[n] || held[k]!=panel->held[k] || !!clips[k]!=!!panel->clipUntil[k]){
    [panel setNeedsDisplayInRect:NSMakeRect(563+96*i,39,58,226)];
    break;
   }
  }
 }
 if(analyzing||(!mixValid&&directMode<0))return;
 for(int i=0;i<6;i++){
  int src=mixValid?matrix.route[[self slotAt:i]]:[self slotAt:i];
  if(src<0 || src>=6)continue;
  int n=src<4?src+2:src-4;
  if(samples[n]!=panel->samples[n]){
   int x=226+107*(i/2)+52*(i%2);
   [panel setNeedsDisplayInRect:NSMakeRect(x-11,89,32,18)];
   [panel setNeedsDisplayInRect:NSMakeRect(x-1,117,12,155)];
  }
 }
}
static NSString *outputChannelText(int raw){
 return raw==INT16_MIN?@"−∞":[NSString stringWithFormat:@"%.1f",raw/256.];
}
-(NSString*)outputLevelText:(int)pair {
 if(!panel->online)return @"—";
 Outputs o=panel->current;
 if(muted(&o,pair))return @"Muted";
 int l=o.raw[2*pair],r=o.raw[2*pair+1];
 if(l==r)return [NSString stringWithFormat:@"%.1f dB",l/256.];
 return [NSString stringWithFormat:@"%@/%@",outputChannelText(l),outputChannelText(r)];
}
-(NSString*)unmuteTarget:(int)pair {
 Outputs o=panel->current;
 if(!panel->online||!muted(&o,pair))return nil;
 if(!(o.savedMask&(1<<pair)))return @"-36.0 dB";
 int l=o.saved[2*pair],r=o.saved[2*pair+1];
 if(l==r)return [outputChannelText(l) stringByAppendingString:@" dB"];
 return [NSString stringWithFormat:@"%@/%@ dB",outputChannelText(l),outputChannelText(r)];
}
-(NSString*)consoleNotice {
 if(!panel->online&&panel->state.length)return @"Panel offline · Audio may still be playing";
 return outputNotice;
}
-(void)drawConsole {
 BOOL dark=theme.selectedSegment==1,ok=panel->online;
 int ink=dark?0xdadfe2:0x202427,paper=dark?0x32363b:0xe7e9e8;
 int base=dark?0x101215:0x141719,lit=dark?0x55cba0:0x64e1ac,white=dark?0xe3e7ea:0xf5f7f6;
 int mutedInk=0xaab3b5,well=dark?0x181b1f:0x202427;
 box(panel.bounds,paper,0);box(NSMakeRect(193,0,341,367),base,0);
 if([panel needsToDrawRect:NSMakeRect(0,0,746,36)]){
  type(@"INPUTS",104,21,12,ink,600,100);type(@"OUTPUTS",640,21,12,ink,600,80);
  symbol(@"speaker.wave.2.fill",591,21,11,ink);symbol(@"headphones",688,21,12,ink);
 }
 for(int i=0;i<2;i++){
  int x=60+88*i,o=592+96*i;
  box(NSMakeRect(x-17,40,34,288),well,5);box(NSMakeRect(x-17,312,34,45),base,8);
  // Keep the selector, phantom indicator and bottom controls out of meter-only draws.
  if([panel needsToDrawRect:NSMakeRect(x-15,41,30,38)]){
   box(NSMakeRect(x-14,43,28,35),0x394145,3);
   int mode=panel->modes[i];
   symbol(!ok||mode<0?@"minus":mode==MIC?@"mic.fill":mode==LINE?@"waveform":@"guitars.fill",x,56,13,white);
   symbol(@"chevron.down",x,70,7,mutedInk);
  }
  if([panel needsToDrawRect:NSMakeRect(x-49,56,31,47)]){
   line(x-34,66,x-34,58,0x859094,1);line(x-34,58,x-20,58,0x859094,1);
   NSButton *phantom=settings[i][3];
   lamp(x-34,79,ok&&phantom.state,phantom.enabled,dark,0xff524e);
   textAt(@"48V",x-34,94,9.4,ink);
  }
  int d=x+31;
  if([panel needsToDrawRect:NSMakeRect(d-14,103,28,39)]){
   BOOL known=ok&&directMode>=0&&!directPending;
   line(x+19,106,d,106,0x859094,1);line(d,106,d,109,0x859094,1);
   lamp(d,119,known&&directButton[i].state,known,dark,0x23a57e);
   type(directPending?@"…":@"Direct",d,134,8.6,ink,500,26);
  }
  if([panel needsToDrawRect:NSMakeRect(x-48,360,96,50)]){
   int xx[]={x-24,x+24,x},yy[]={369,369,374},indices[]={2,4,5};
   for(int j=0;j<3;j++){
    NSButton *b=settings[i][indices[j]];
    lamp(xx[j],yy[j],ok&&b.state,[self lampAvailable:i index:indices[j]],dark,0x23a57e);
   }
   textAt(@"Ø",x+24,384,9.4,ink);
   textAt(@"Pad",x,389,9.4,ink);line(x-28,387,x-23,382,ink,1);line(x-23,382,x-19,382,ink,1);
  }
  if([panel needsToDrawRect:NSMakeRect(x-18,80,36,219)]){
   meterNumber(!ok?@"—":panel->clipUntil[i]?@"OVR":levelText(db(panel->held[i])),x,89,9,panel->clipUntil[i]?0xff5650:lit,31);
   bar(x-8,98,16,199,ok?[self barLevel:channels[i]]:-96,ok?db(panel->held[i]):-96,ok&&panel->clipUntil[i],lit);
  }
  if([panel needsToDrawRect:NSMakeRect(x-21,302,42,58)]){
   int gain=ok?inputValue(inputState,i,GAIN):-1;
   dialAt(x,324,13,(gain+panel->gainOffset[i])/42.,lit,ink,dark);
   textAt(gain<0?@"—":[NSString stringWithFormat:@"+%d",gain],x,349,8.5,white);
  }
  box(NSMakeRect(o-28,40,56,318),well,6);box(NSMakeRect(o-28,305,56,53),base,9);
  if([panel needsToDrawRect:NSMakeRect(o-29,39,58,226)]){
   double peak=-96;BOOL clip=NO;
   for(int j=0;j<2;j++){
    int k=2+i*2+j;double held=ok?db(panel->held[k]):-96;
    bar(o-20+23*j,57,17,206,ok?[self barLevel:channels[k]]:-96,held,ok&&panel->clipUntil[k],lit);
    peak=MAX(peak,held);clip|=panel->clipUntil[k]>0;
   }
   meterNumber(!ok?@"—":clip?@"OVR":[levelText(peak) stringByAppendingString:@" dB"],o,49,9,clip?0xff5650:lit,52);
  }
  Outputs outState=panel->current;BOOL off=ok&&muted(&outState,i);
  if(ok&&!off&&panel->displayOffset[i]){
   outState.raw[2*i]+=panel->displayOffset[i];
   outState.raw[2*i+1]+=panel->displayOffset[i];
  }
  if([panel needsToDrawRect:NSMakeRect(o-36,271,72,72)]){
   int l=outState.raw[i*2],r=outState.raw[i*2+1];
   dialAt(o,307,30,!ok||off?0:(MAX(l,r)/256.+60)/60,lit,ink,dark);
  }
  if([panel needsToDrawRect:NSMakeRect(o-45,341,90,69)]){
   NSString *level=off?[self unmuteTarget:i]:[self outputLevelText:i];
   int levelInk=off?mutedInk:white;
   if([level containsString:@"/"]){
    // Leave space for two signed values without narrowing their digits.
    box(NSMakeRect(o-42,341,84,17),base,5);
    type(level,o,349,9,levelInk,600,80);
   }else type(level,o,349,10,levelInk,600,52);
   lamp(o-25,371,ok&&dimButtons[i].state,dimButtons[i].enabled,dark,0xe7ae41);
   lamp(o,374,off,monitorButtons[i].enabled,dark,0xf05249);
   lamp(o+25,371,ok&&mixValid&&(mixState.mono&(1<<i)),mono.enabled,dark,0x23a57e);
   textAt(@"Dim",o-25,386,8.5,ink);textAt(@"Mute",o,389,8.5,ink);textAt(@"Mono",o+25,386,8.5,ink);
  }
 }
 if(ok&&directMode==D71Blank&&!directPending&&[panel needsToDrawRect:NSMakeRect(76,161,56,31)]){
  box(NSMakeRect(77,163,54,27),0x394145,5);
  type(@"Mute both",104,176,9,white,600,52);
 }
 if([panel needsToDrawRect:NSMakeRect(80,270,48,90)]){
  textAt(@"Link",104,285,9.5,ink);lamp(104,302,inputLink.state,inputLink.enabled,dark,0x23a57e);
  textAt(@"PreAmp",104,335,9,ink);textAt(@"Gain",104,347,9,ink);
 }
 if([panel needsToDrawRect:NSMakeRect(193,0,341,22)]){
  box(NSMakeRect(193,0,341,22),0x24292c,0);
  box(NSMakeRect(analyzing?366:195,2,166,18),0x414a51,3);
  textAt(@"Mixer",278,11,11,analyzing?mutedInk:white);
  textAt(@"Analyze",449,11,11,analyzing?white:mutedInk);
 }
 if([panel needsToDrawRect:NSMakeRect(193,367,341,43)]){
  NSString *notice=[self consoleNotice];
  if(notice.length){
   box(NSMakeRect(197,375,333,27),0x24292c,4);
   type(notice,363.5,388.5,11,0xffca78,600,321);
  }else wordmark(dark);
 }
 if(analyzing){
  if([panel needsToDrawRect:NSMakeRect(193,22,341,345)])[self drawAnalysis];
  return;
 }
 if([panel needsToDrawRect:NSMakeRect(193,22,341,23)]){
  int pair=(int)mixPair.selectedSegment;
  box(NSMakeRect(193,22,341,23),0x24292c,0);box(NSMakeRect(197+151*pair,23,148,21),dark?0x414a51:0x394043,3);
  symbol(@"speaker.wave.2.fill",216,33,11,pair?mutedInk:lit);
  textAt(@"Speaker Mix",277,33,11.5,pair?mutedInk:white);
  symbol(@"headphones",365,33,11,pair?lit:mutedInk);
  textAt(@"Headphone Mix",430,33,11.5,pair?white:mutedInk);symbol(@"gearshape",515,33,12,white);
 }
 if([panel needsToDrawRect:NSMakeRect(193,45,341,20)]){
  type([self mixMessage],364,55,12,[self editableMix]?white:0xffca78,500,326);
 }
 for(int j=0;j<3;j++){
  int dx=j*107,x=257+dx,first=[self slotAt:j*2];
  BOOL linked=mixLink[first/2].state;
  for(int i=0;i<2;i++){
   int k=first+i,m=226+dx+52*i;
   double f=248.5+dx+17*i;
   int src=mixValid?matrix.route[k]:directMode>=0?k:-1;
   BOOL directRow=!mixValid&&directMode>=0&&k>=4;
   BOOL directOn=directRow&&(directMode&(1<<(k-4)));
   double v=ok&&src>=0?db(panel->samples[src<4?src+2:src-4]):-96;
   BOOL edit=[self editableMix]&&mixLevel[k].enabled;
   if((!linked||i==0) && [panel needsToDrawRect:NSMakeRect(x-33,63,66,26)]){
    int p=linked?x-1:x-20+39*i;
    double a=(directRow?(directOn&&(directMode&4)?(k==4?-1:1):0):mixPan[k].doubleValue)*2.35;
    dot(p,76,10,0x50585e);dot(p,76,8,base);
    line(p+9*sin(a),76-9*cos(a),p+2*sin(a),76-2*cos(a),edit?white:mutedInk,1.7);
   }
   if([panel needsToDrawRect:NSMakeRect(m-11,89,32,183)]){
    meterNumber(src<0?@"—":levelText(v),m+5,98,9,lit,29);
    bar(m,118,10,153,ok&&src>=0&&src<6?[self barLevel:src<4?src+2:src-4]:-96,-96,NO,lit);
   }
   if([panel needsToDrawRect:NSMakeRect(f-10,101,20,172)]){
    box(NSMakeRect(f-1,118,2,153),0x50585e,1);
    double level=directRow?(directOn?0:-128):mixLevel[k].doubleValue,y=128-132*level/128;
    box(NSMakeRect(f-6,y-10,12,20),edit?(dark?0xa1adb3:0xb6c2c6):0x737c80,2);
    line(f-5,y,f+5,y,0x15191c,1.6);
    NSString *gainLabel=src<0||(!mixValid&&src<4&&level<=-128)?@"—":level<=-128?@"−∞":[NSString stringWithFormat:@"%.0f",level];
    type(gainLabel,f,y-17,8.5,white,600,16);
   }
   if(![panel needsToDrawRect:NSMakeRect(220+dx+51*i,301,24,46)])continue;
   for(int l=0;l<2;l++){
    NSButton *button=l?mixSolo[k]:mixMute[k];
    int ax=222+dx+51*i,by=303+22*l;
    box(NSMakeRect(ax,by,20,19),button.state?(l?0x218353:0xc03d36):0x262d30,3);
    type(l?@"S":@"M",ax+10,by+9.5,10.2,edit?white:0x99a0a3,600,18);
   }
  }
  if(![panel needsToDrawRect:NSMakeRect(x-52,278,104,58)])continue;
  int a=mixValid?matrix.route[first]:-1,b=mixValid?matrix.route[first+1]:-1;
  NSString *caption=@"";
  if(!mixValid&&directMode>=0)caption=first==4?@"Inputs 1–2":first==0?@"DAW 1–2":@"DAW 3–4";
  else if(!mixValid)caption=[NSString stringWithFormat:@"Slot %d / %d",first+1,first+2];
  else if(a>=0&&a%2==0&&b==a+1)caption=a==4?@"Inputs 1–2":a==0?@"DAW 1–2":@"DAW 3–4";
  else caption=[NSString stringWithFormat:@"%@ / %@",mixSources[first].stringValue,mixSources[first+1].stringValue];
  type(caption,x,288,9.6,white,500,99);
  textAt(@"LINK",x,311,8,mutedInk);dot(x,325,6.6,0x50585e);dot(x,325,4.6,linked?lit:base);
 }
}
-(void)chooseSource:(NSMenuItem*)item {
 NSButton *button=inputButtons[item.tag];
 if(button.enabled&&panel->online&&!switching)[self input:button];
}
-(void)consolePress:(NSPoint)p {
 BOOL center=p.x>=193&&p.x<534;
 if(center&&p.y>=0&&p.y<22){[self selectAnalysis:p.x>=364];return;}
 dragControl=nil;
 if(center&&analyzing){[self analysisPress:p];return;}
 if(center&&p.y>=22&&p.y<45){
  if(p.x>=497)[self showPrefsPage:nil];
  else if(!switching){mixPair.selectedSegment=p.x>=347;[self displayMix];}
  return;
 }
 if(switching&&(adjustingLevel||pendingMutes)&&panel->online){
  for(int i=0;i<2;i++)if(fabs(p.x-(592+96*i))<11&&fabs(p.y-374)<11){
   [self deferMute:i];return;
  }
 }
 if(switching)return;
 if(NSPointInRect(p,NSMakeRect(201,45,325,20))){
  if(!panel->online)[self refresh:refreshButton];
  else if(blank81&&!mixValid)[self offerStereo81];
  else if(![self editableMix])[self openMixer:nil];
  return;
 }
 if(!panel->online)return;
 BOOL (^near)(double,double,double,double)=^BOOL(double x,double y,double dx,double dy){
  return fabs(p.x-x)<dx&&fabs(p.y-y)<dy;
 };
 if(directMode==D71Blank&&near(104,176,27,14)){[self directRequest:0];return;}
 for(int i=0;i<2;i++)if(near(91+88*i,119,10,10)){
  if(directButton[i].enabled)[directButton[i] performClick:nil];
  return;
 }
 if(near(104,302,11,11)){[inputLink performClick:nil];return;}
 for(int i=0;i<2;i++){
  int x=60+88*i,o=592+96*i;
  if(near(x,60,17,20)){
   NSMenu *menu=[NSMenu new];menu.autoenablesItems=NO;
   for(int j=i*3;j<i*3+3;j++){
    NSMenuItem *item=[menu addItemWithTitle:inputButtons[j].title action:@selector(chooseSource:) keyEquivalent:@""];
    item.tag=j;item.target=self;item.state=inputButtons[j].state;item.enabled=inputButtons[j].enabled;
   }
   [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(x-14,78) inView:panel];return;
  }
  int xx[]={x-24,x-34,x+24,x},yy[]={369,79,369,374};
  for(int j=0;j<4;j++)if(near(xx[j],yy[j],11,11)){
   if(settings[i][j+2].enabled)[settings[i][j+2] performClick:nil];return;
  }
  if(near(o-25,371,11,11)){[dimButtons[i] performClick:nil];return;}
  if(near(o,374,11,11)){[monitorButtons[i] performClick:nil];return;}
  if(near(o+25,371,11,11)&&blank81&&!mixValid){[self offerStereo81];return;}
  if(near(o+25,371,11,11)&&mono.enabled){
   MixState desired=mixState;desired.mono^=1u<<i;[self applyMixState:desired read:NO];return;
  }
 }
 if(![self editableMix])return;
 for(int j=0;j<3;j++){
  int dx=107*j,x=257+dx,first=[self slotAt:2*j];
  if(near(x,325,11,12)){if(mixLink[first/2].enabled)[mixLink[first/2] performClick:nil];return;}
  BOOL linked=mixLink[first/2].state;
  for(int i=0;i<2;i++){
   int k=first+i;
   if(!mixLevel[k].enabled)continue;
   if(near(232+dx+51*i,312,10,10)){[mixMute[k] performClick:nil];return;}
   if(near(232+dx+51*i,334,10,10)){[mixSolo[k] performClick:nil];return;}
   if(near(248.5+dx+17*i,194,8.5,78))dragControl=mixLevel[k];
   if((!linked||!i)&&near(linked?x-1:x-20+39*i,76,14,14)&&mixPan[k].enabled)dragControl=mixPan[k];
   if(dragControl){dragY=p.y;dragStart=dragControl.doubleValue;return;}
  }
 }
}
-(void)resetMixerDrag {
 NSSlider *control=dragControl;
 dragControl=nil;
 if(!control||analyzing||![self editableMix]||!control.enabled)return;
 int k=(int)control.tag;
 if(control==mixLevel[k]&&dragStart<=-128){
  if(!outputNotice)[self showOutputNotice:[NSString stringWithFormat:@"%@ · Drag up to raise from −∞",mixSources[k].stringValue]];
  return;
 }
 BOOL stereo=k<4||(directMode&D71Link);
 BOOL linked=mixLink[k/2].state;
 double pan=linked||!stereo?0:(k%2?1:-1);
 double target=control==mixPan[k]?pan:0;
 if(control.doubleValue==target)return;
 control.doubleValue=target;
 [self editMix:control];
}
-(void)consoleDrag:(NSPoint)p finish:(BOOL)finish {
 if(analyzing||!dragControl)return;
 NSSlider *control=dragControl;
 if(![self editableMix]||!control.enabled){dragControl=nil;[self displayMix];return;}
 int k=(int)control.tag;
 double step=control==mixPan[k]?1./75:128./132;
 control.doubleValue=MAX(control.minValue,MIN(control.maxValue,dragStart+(dragY-p.y)*step));
 panel.needsDisplay=YES;
 if(finish){
  dragControl=nil;
  if(fabs(control.doubleValue-dragStart)>0.0001)[self editMix:control];
 }
}
-(void)switchOutput:(id)sender {
 if(monitorButtons[2].enabled)[monitorButtons[2] performClick:nil];
}
