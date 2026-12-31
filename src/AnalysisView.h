// Included inside Controller. Hit regions use the panel's original coordinates.
-(void)updateAnalysis {
 reading=(AnalysisReading){.level=-120};
 NSUInteger revision=++analysisRevision;
 __weak Controller *weakSelf=self;
 [analysis configure:options receive:^(AnalysisReading value){
  Controller *owner=weakSelf;
  if(!owner||!owner->analyzing||revision!=owner->analysisRevision)return;
  owner->reading=value;
  [owner->panel setNeedsDisplayInRect:NSMakeRect(193,80,341,250)];
 }];
 [panel setNeedsDisplayInRect:NSMakeRect(193,22,341,345)];
}
-(void)analysisPress:(NSPoint)p {
 if(options.source!=3&&[inputStatus isEqual:@"Microphone access denied"]&&NSPointInRect(p,NSMakeRect(449,329,79,30))){
#ifndef FORTE_TEST
  [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:@"x-apple.systempreferences:com.apple.preference.security?Privacy_Microphone"]];
#endif
  return;
 }
 if(p.y>=24&&p.y<50){
  AnalysisMode mode=(int)((p.x-193)*ModuleCount/341);
  if(mode==options.mode)return;
  options.mode=mode;
  if(mode==Correlation&&options.source!=3)options.source=2;
  if(mode==Tuner&&options.source>=2){options.source=0;options.macEnabled=false;}
  [self updateAnalysis];return;
 }
 int sourceCount=options.mode==Tuner?2:4;
 if(p.y>=52&&p.y<78){
  int source=(p.x-193)*sourceCount/341;
  if(options.mode==Correlation&&source<2)return;
  if(source==options.source){
   if(source!=3)return;
   if(options.macEnabled){
    if(![inputStatus hasPrefix:@"Check system audio access"]&&![inputStatus hasPrefix:@"No Mac audio"])return;
    options.macEnabled=false;
    [self updateAnalysis];
   }
  }
  options.source=source;
  options.macEnabled=source==3;
  if(source==3)inputStatus=@"Checking Mac output…";
 }else if(options.mode==Tuner&&p.y>=280&&p.y<310&&fabs(p.x-364)<84&&fabs(p.x-364)>49){
  int ref=options.reference+(p.x>364?1:-1);
  if(ref<432||ref>446)return;
  options.reference=ref;
 }else if(options.mode==Spectrum&&p.y>=290&&p.y<318){
  if(p.x>=201&&p.x<313){
   options.fine=p.x>=257;
  }else if(p.x>=389&&p.x<529){
   tiltIndex=(int)((p.x-389)/35);
   [panel setNeedsDisplayInRect:NSMakeRect(193,80,341,240)];
   return;
  }else return;
 }else if(options.mode==Loudness&&p.y>=290&&p.y<320&&fabs(p.x-364)<50){
  // Reset both the peak hold and measurement windows.
 }else return;
 [self updateAnalysis];
}
-(void)drawAnalysis {
 int white=0xf5f7f6,soft=0xaab3b5,accent=0x64e1ac;
 NSArray *modes=@[@"Tuner",@"Loudness",@"Correlation",@"Spectrum"];
 for(int i=0;i<ModuleCount;i++){
  double w=341./ModuleCount;
  double center=193+(i+.5)*w;
  type(modes[i],center,36,11,i==options.mode?accent:soft,600,w-6);
  if(i==options.mode)box(NSMakeRect(center-10,46,20,1.5),accent,0);
 }
 NSArray *sources=options.mode==Tuner?@[@"Input 1",@"Input 2"]:@[@"Input 1",@"Input 2",@"Stereo",@"Mac Out"];
 for(int i=0;i<sources.count;i++){
  double w=341./sources.count,x=193+i*w;
  box(NSMakeRect(x+4,52,w-8,25),i==options.source?0x414a51:0x24292c,3);
  type(sources[i],x+w/2,64,11,i==options.source?white:options.mode==Correlation&&i<2?0x636c70:soft,500,w-12);
 }
 if(options.source!=3&&[inputStatus isEqual:@"Microphone access denied"]){
  type(inputStatus,321,344,10.5,soft,500,241);
  box(NSMakeRect(449,329,79,30),0x414a51,4);
  textAt(@"Settings",488,344,12,white);
 }else type(inputStatus,364,344,10,soft,500,320);
 if(options.mode==Spectrum){
  SpectrumReading *v=&reading.spectrum;
  for(int i=0;i<=4;i++){
   int y=101+35*i;
   line(229,y,517,y,0x374146,1);
   type([NSString stringWithFormat:@"%d",-24*i],211,y,9,soft,500,28);
  }
  if(v->ready){
   SpectrumTrace *curve=&v->trace[tiltIndex];
   NSBezierPath *peakLine=[NSBezierPath bezierPath];
   for(int i=0;i<Bands;i++){
    double x=230.5+3*i,y=101+140*fmin(96,fmax(0,-curve->db[i]))/96;
    if(y<241)box(NSMakeRect(x-1,y,2,241-y),accent,0);
    NSPoint point=NSMakePoint(x,101+140*fmin(96,fmax(0,-curve->hold[i]))/96);
    if(i)[peakLine lineToPoint:point];else [peakLine moveToPoint:point];
   }
   [rgb(0xffca78) setStroke];[peakLine stroke];
  }
  NSArray *axis=@[@"20",@"200",@"2k",@"20k Hz"];
  for(int i=0;i<4;i++)type(axis[i],229+95*i,254,9,soft,500,38);
  analysisNumber(v->frequency?[NSString stringWithFormat:@"%.1f",v->frequency]:@"—",327,275,12,white,500);
  textAt(@"Hz",341,275,12,soft);
  analysisNumber(v->frequency?[NSString stringWithFormat:@"%.1f",v->peak]:@"—",408,275,12,white,500);
  textAt(@"dBFS",430,275,12,soft);
  for(int i=0;i<2;i++){
   box(NSMakeRect(203+56*i,290,52,28),i==options.fine?0x414a51:0x24292c,3);
   type(i?@"4096 FFT":@"2048 FFT",229+56*i,304,10,white,500,49);
  }
  type(@"Tilt · 1 kHz",351,298,10,soft,500,69);
  type(@"dB/oct",351,310,9,soft,500,69);
  NSArray *slopes=@[@"0",@"3",@"4.5",@"6"];
  for(int i=0;i<TiltCount;i++){
   box(NSMakeRect(391+35*i,290,31,28),i==tiltIndex?0x414a51:0x24292c,3);
   type(slopes[i],406.5+35*i,304,11,i==tiltIndex?accent:white,600,31);
  }
  return;
 }
 if(options.mode==Correlation){
  StereoReading s=reading.stereo;
  if(s.valid)analysisNumber([NSString stringWithFormat:@"%+.2f",s.phase],417,138,40,white,600);
  else type(@"—",364,138,40,white,600,310);
  line(226,193,502,193,0x50585e,4);
  for(int i=-1;i<=1;i++){
   int x=364+138*i;
   line(x,185,x,201,soft,1);
   textAt(i<0?@"−1":i?@"+1":@"0",x,215,10,soft);
  }
  if(s.valid)dot(364+s.phase*138,193,6,s.phase<0?0xffad70:accent);
  for(int i=0;i<2;i++){
   double v=i?s.side:s.mid;
   textAt(i?@"Side":@"Mid",290+148*i,252,12,soft);
   analysisNumber(reading.valid&&isfinite(v)?[NSString stringWithFormat:@"%.1f",v]:@"—",293+148*i,276,15,white,600);
   textAt(@"dBFS",318+148*i,276,12,soft);
  }
  type(s.valid?@"Stereo · 400 ms":@"Waiting for both channels",364,311,11,soft,500,308);
  return;
 }
 if(options.mode==Loudness){
  LoudReading v=reading.loud;
  NSArray *labels=@[@"Momentary · 400 ms",@"Short-term · 3 s",@"True peak",@"RMS · 400 ms",@"Peak hold"];
  double values[]={v.momentary,v.shortTerm,v.peak,v.rms,v.held};
  for(int i=0;i<5;i++){
   NSString *unit=i<2?@"LUFS":i==3?@"dBFS":@"dBTP";
   NSString *value=reading.valid&&isfinite(values[i])?[NSString stringWithFormat:@"%.1f",values[i]]:@"—";
   NSFont *font=inter(12,500);
   double width=[labels[i] sizeWithAttributes:@{NSFontAttributeName:font}].width;
   type(labels[i],222+MIN(width,152)/2,106+29*i,12,soft,500,152);
   analysisNumber(value,439,106+29*i,16,values[i]>0?0xff7968:white,600);
   textAt(unit,464,106+29*i,11,soft);
  }
  textAt(@"Headroom",319,254,12,soft);
  analysisNumber(reading.valid&&isfinite(v.held)?[NSString stringWithFormat:@"%+.1f",-v.held]:@"—",403,254,12,accent,500);
  textAt(@"dB",417,254,12,soft);
  analysisNumber([NSString stringWithFormat:@"%u",v.clips],312,275,11,v.clips?0xff7968:soft,500);
  textAt(@"clips · Last at",354,275,11,soft);
  analysisNumber(v.clips?[NSString stringWithFormat:@"%.2f",v.lastClip]:@"—",461,275,11,soft,500);
  textAt(@"s",470,275,11,soft);
  box(NSMakeRect(314,290,100,30),0x303639,4);textAt(@"Reset meters",364,305,12,white);
  return;
 }
 NSArray *notes=@[@"C",@"C♯",@"D",@"D♯",@"E",@"F",@"F♯",@"G",@"G♯",@"A",@"A♯",@"B"];
 BOOL signal=reading.hz>0;
 NSString *name=signal?[NSString stringWithFormat:@"%@%d",notes[reading.note%12],reading.note/12-1]:@"—";
 int shade=32+208*reading.opacity;
 type(name,364,136,52,signal?shade*0x010101:soft,600,290);
 for(int i=-10;i<=10;i++){
  double x=364+i*13;
  line(x,198,x,198-(i%5?7:14),i?soft:accent,1);
 }
 if(signal)dot(364+reading.cents*2.6,191,4,accent);
 if(signal){
  analysisNumber([NSString stringWithFormat:@"%.2f",reading.hz],323,222,14,white,500);
  textAt(@"Hz",339,222,13,soft);
  analysisNumber([NSString stringWithFormat:@"%+.1f",reading.cents],411,222,14,white,500);
  textAt(@"cents",436,222,13,soft);
 }else type(@"No signal",364,222,14,white,500,300);
 analysisNumber(reading.level<=-100?@"—":[NSString stringWithFormat:@"%.1f",reading.level],364,249,11,soft,500);
 textAt(@"dBFS",385,249,11,soft);
 type([NSString stringWithFormat:@"A4  %d Hz",options.reference],364,295,12,white,500,98);
 for(int i=-1;i<=1;i+=2){
  box(NSMakeRect(348+i*66,281,32,28),0x24292c,3);
  textAt(i<0?@"−":@"+",364+i*66,295,15,white);
 }
}
