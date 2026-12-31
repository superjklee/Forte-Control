#import <Cocoa/Cocoa.h>
#include "meter.h"
#include "meter_motion.h"
#include "volume.h"
#include "recovery.h"
#include "input.h"
#include "Live.h"
#include "panelMenu.h"
#include "mixer.h"
#include "direct71_usb.h"
#include "mix72_usb.h"
#include "Stereo81.h"
#include "MixerLog80.h"
#include "preset.h"
#include "legacy.h"
#include "rate.h"
#import "Analyze.h"
#include "strip.h"
#include <unistd.h>
#include <sys/sysctl.h>
static NSString *dimConnection(void){
 uint64_t identity=attachmentID();
 char boot[64]={0};size_t size=sizeof boot;
 if(!identity||sysctlbyname("kern.bootsessionuuid",boot,&size,NULL,0)||!boot[0])return nil;
 return [NSString stringWithFormat:@"%s-%llu",boot,(unsigned long long)identity];
}
static NSColor *rgb(int n){
 return [NSColor colorWithSRGBRed:(n>>16)/255. green:(n>>8&255)/255. blue:(n&255)/255. alpha:1];
}
static void box(NSRect r,int c,int radius){
 [rgb(c) setFill]; [[NSBezierPath bezierPathWithRoundedRect:r xRadius:radius yRadius:radius] fill];
}
#include "Drawing.h"
#include "AnalysisNumber.h"
@protocol ConsoleOwner
-(void)drawConsole;
-(void)consolePress:(NSPoint)p;
-(void)resetMixerDrag;
-(void)consoleDrag:(NSPoint)p finish:(BOOL)finish;
@end
@interface KnobView : NSView { @public id target; SEL action; int tag,step; double accum,lastY; }
@end
@implementation KnobView
-(BOOL)isFlipped{return YES;}
-(void)emit:(int)dir{step=dir;[NSApp sendAction:action to:target from:self];}
-(void)mouseDown:(NSEvent*)e{lastY=[self convertPoint:e.locationInWindow fromView:nil].y;accum=0;}
-(void)mouseDragged:(NSEvent*)e{
 double y=[self convertPoint:e.locationInWindow fromView:nil].y;
 accum+=lastY-y;lastY=y;
 while(accum>=8){accum-=8;[self emit:1];}
 while(accum<=-8){accum+=8;[self emit:-1];}
}
-(void)scrollWheel:(NSEvent*)e{
 accum+=e.scrollingDeltaY*(e.hasPreciseScrollingDeltas?0.35:8);
 while(accum>=8){accum-=8;[self emit:1];}
 while(accum<=-8){accum+=8;[self emit:-1];}
}
@end
@interface Panel : NSView {
 @public UInt16 samples[18], held[6]; double holdUntil[6];
 double clipUntil[6],peakSeconds,clipSeconds;
 NSString *state,*modeName; BOOL online; int frames; Outputs current;
 double gainOffset[2]; unsigned gainMotion[2];
 int displayOffset[2],motionID[2];
 int modes[2]; __weak id<ConsoleOwner> owner;
}
@end
@implementation Panel
// Keep receiving live state while hidden, then paint the latest snapshot once.
-(void)requestRedraw{if(!NSApp.hidden)self.needsDisplay=YES;}
-(void)refreshAfterUnhide:(NSNotification*)note{self.needsDisplay=YES;}
// Only the painting uses intermediate values. Never queue additional USB work.
-(void)animateGain:(int)ch from:(int)old to:(int)value {
 if(old==value&&online)return;
 unsigned token=++gainMotion[ch];
 double travel=old-value+gainOffset[ch];gainOffset[ch]=0;
 if(!online||old<0||value<0||abs(old-value)>4||NSApp.hidden||!self.window.visible||self.window.miniaturized)return;
 for(int frame=0;frame<16;frame++){
  void (^draw)(void)=^{
   if(token!=self->gainMotion[ch])return;
   self->gainOffset[ch]=travel*(15-frame)/16.;
   [self setNeedsDisplayInRect:NSMakeRect(42+88*ch,306,36,36)];
  };
  if(!frame)draw();
  else dispatch_after(dispatch_time(DISPATCH_TIME_NOW,frame*17*NSEC_PER_MSEC),dispatch_get_main_queue(),draw);
 }
}
-(BOOL)animateLevel:(Outputs)next{
 int pair=next.pair;
 if(pair<0||pair>1||!online||current.pair!=pair||current.turns==next.turns||
    current.dimMask!=next.dimMask||current.previous!=next.previous||
    NSApp.hidden||!self.window.visible||self.window.miniaturized)return NO;
 int k=pair*2,delta=current.raw[k]-next.raw[k];
 if(!delta||abs(delta)>10*256||delta!=current.raw[k+1]-next.raw[k+1]||
    memcmp(current.raw+(2-k),next.raw+(2-k),2*sizeof(int16_t)))return NO;
 for(int j=k;j<k+2;j++)if(current.raw[j]==INT16_MIN||next.raw[j]==INT16_MIN)return NO;
 int token=++motionID[pair];
 NSRect area=NSMakeRect(549+96*pair,270,86,89);
 // Start from the visible position if a new reading interrupts the glide.
 int travel=delta+displayOffset[pair];
 enum {glideFrames=16, spacingMs=17};
 displayOffset[pair]=travel*(glideFrames-1)/glideFrames;
 [self setNeedsDisplayInRect:area];
 for(int frame=1;frame<glideFrames;frame++){
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW,frame*spacingMs*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
   if(token!=self->motionID[pair])return;
   if(!self->online||NSApp.hidden||!self.window.visible||self.window.miniaturized||
      self->current.raw[k]!=next.raw[k]||self->current.raw[k+1]!=next.raw[k+1]){
    self->motionID[pair]++;self->displayOffset[pair]=0;return;
   }
   self->displayOffset[pair]=travel*(glideFrames-1-frame)/glideFrames;
   [self setNeedsDisplayInRect:NSMakeRect(558+96*pair,273,68,68)];
  });
 }
 return YES;
}
-(void)updatePeaksAt:(double)time reset:(BOOL)reset{
 for(int i=0;i<6;i++){
  UInt16 sample=samples[channels[i]];
  if(reset||time>=holdUntil[i])held[i]=0;
  if(reset||time>=clipUntil[i])clipUntil[i]=0;
  if(sample>=65520)clipUntil[i]=time+clipSeconds;
  if(sample>=16&&sample>=held[i]){
   held[i]=sample;
   holdUntil[i]=time+peakSeconds;
  }
 }
}
-(BOOL)isFlipped{return YES;}
-(void)drawRect:(NSRect)r{[owner drawConsole];}
-(NSPoint)location:(NSEvent*)e{return [self convertPoint:e.locationInWindow fromView:nil];}
-(void)mouseDown:(NSEvent*)e{[owner consolePress:[self location:e]];if(e.clickCount==2)[owner resetMixerDrag];}
-(void)mouseDragged:(NSEvent*)e{[owner consoleDrag:[self location:e] finish:NO];}
-(void)mouseUp:(NSEvent*)e{[owner consoleDrag:[self location:e] finish:YES];}
@end
@interface PreferencesCanvas : NSView @end
@implementation PreferencesCanvas
-(void)drawRect:(NSRect)dirty { [NSColor.windowBackgroundColor setFill]; NSRectFill(self.bounds); }
@end
@interface Controller : NSObject<NSApplicationDelegate,NSWindowDelegate,ConsoleOwner>{
 NSButton *directButton[2];
 int directMode; uint64_t directID; BOOL directPending;
 NSWindow *preferences; NSSegmentedControl *theme; NSTextField *presetNote,*deviceNote;
 NSWindow *window; Panel *panel; NSButton *toggle,*flip; NSSlider *light;
 MeterMotion meterMoves[10];
 double meterPaint[10];
 NSTimer *meterTimer;
 dispatch_queue_t queue; BOOL busy,enabled,usbOpened; Forte dev; Frame last,pendingFrame; int cursor; BOOL drawing,reloadMix;
 NSButton *demo,*refreshButton; double sweepEnd; int demoCount; BOOL restore;
 NSButton *monitorButtons[3]; BOOL switching;
 NSString *outputNotice;
 NSUInteger noticeRevision;
 BOOL adjustingLevel;
 unsigned pendingMutes; // Main thread only. Never defer an unmute or a toggle.
 NSButton *dimButtons[2],*inputLink,*mono;
 NSButton *inputButtons[6],*settings[2][6];
 UInt16 inputState[18];
 NSPopUpButton *rotation,*press,*dawChoice;
 LiveControls live;
 int panelMode;
 BOOL wasPressed;
 PanelMenu hardwareMenu;
 NSButton *livePermission;
 double lastPanelActivity;
 int inputChannel;
 double lastInputTouch,lastInputTurn;
 int pendingGain;
 int tiltIndex;
 AnalysisOptions options; AnalysisReading reading; NSUInteger analysisRevision;
 BOOL analyzing; ForteAnalysis *analysis; NSString *inputStatus;
 NSSlider *dragControl; double dragY,dragStart;
 Matrix matrix;
 MixState mixState;
 unsigned linkedMix[2];
 NSButton *mixMute[6],*mixSolo[6],*mixLink[3];
 NSSegmentedControl *mixPair;
 NSSlider *mixPan[6],*mixLevel[6];


 NSButton *presetButtons[3],*outputStep[2][2];
 KnobView *gainKnobs[2],*outputKnobs[2];
 NSPopUpButton *peakPopup,*clipPopup,*ratePopup;
 NSTextField *clockStatus;
 NSButton *restoreRate;
 double preferredRate,nextClockCheck,nextRateAttempt,nextPoll;
 NSString *outputConnection;
 uint64_t failedAttachment;
 RecoveryProbe recovery;
 int knobQueue[4];
 NSTextField *mixStatus,*mixSources[6];
 
 BOOL mixValid; uint64_t blank81;
 Dial dial; Outputs out,confirmed; int faults; BOOL owned,startupChecked; double lastDraw,readTime,logTime;
 id panelActivity;
 double intervalStart,priorTick,worstGap;
 BOOL trace,probePending; UInt16 peaks[8],inputPeaks[2]; double peakStart;
 UInt8 lastKeys[4];
 int pollCount; BOOL firstReport;
 BOOL valid,pausedForFault; int ticks; NSTimeInterval retry,activity;
}
@end
@implementation Controller
-(BOOL)applicationSupportsSecureRestorableState:(NSApplication*)app{return YES;}
-(BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)s{return NO;}
#include "AnalysisView.h"
-(void)selectAnalysis:(BOOL)visible {
 if(dragControl){dragControl.doubleValue=dragStart;dragControl=nil;}
 if(analyzing==visible)return;
 analyzing=visible;
 if(!visible)options.macEnabled=false;
 inputStatus=@"Checking Forte input…";
 if(visible&&!analysis){analysis=[ForteAnalysis new];options.reference=440;tiltIndex=DefaultTilt;}
 __weak Controller *weakSelf=self;
 [analysis setVisible:visible report:^(NSString *message){
  Controller *owner=weakSelf;
  if(!owner||!owner->analyzing)return;
  owner->inputStatus=message;
  if(![message isEqual:@"Receiving audio"])owner->reading=(AnalysisReading){.level=-120};
  [owner->panel setNeedsDisplayInRect:NSMakeRect(193,80,341,287)];
 }];
 if(visible)[self updateAnalysis];
 panel.needsDisplay=YES;
}
-(void)applicationWillHide:(NSNotification *)note {[self selectAnalysis:NO];}
-(void)windowWillMiniaturize:(NSNotification *)note {
 if(note.object==window)[self selectAnalysis:NO];
}
-(BOOL)windowShouldClose:(NSWindow *)sender{
 if(sender!=window)return YES;
 [self selectAnalysis:NO];
 [NSApp hide:sender];
 return NO;
}
-(BOOL)applicationShouldHandleReopen:(NSApplication *)app hasVisibleWindows:(BOOL)visible{
 [app unhide:nil];
 [window deminiaturize:nil];
 [window makeKeyAndOrderFront:nil];
 return NO;
}
-(void)applicationDidFinishLaunching:(NSNotification*)note{
 trace=[NSProcessInfo.processInfo.arguments containsObject:@"--trace-mix"];
 probePending=[NSProcessInfo.processInfo.arguments containsObject:@"--probe-mix"];
 queue=dispatch_queue_create("local.forte.usb",DISPATCH_QUEUE_SERIAL);
 window=[[NSWindow alloc]initWithContentRect:NSMakeRect(0,0,895.2,492) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable backing:NSBackingStoreBuffered defer:NO];
 window.title=@"Forte Control";window.releasedWhenClosed=NO;window.delegate=self;
 window.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
 panel=[[Panel alloc]initWithFrame:window.contentView.bounds];window.contentView=panel;panel.bounds=NSMakeRect(0,0,746,410);panel->owner=self;
 [NSNotificationCenter.defaultCenter addObserver:panel selector:@selector(refreshAfterUnhide:) name:NSApplicationDidUnhideNotification object:NSApp];
 panel->peakSeconds=3;panel->clipSeconds=1;
 NSArray *args=NSProcessInfo.processInfo.arguments;
 if([args containsObject:@"--recover-muted"]){
  confirmed=(Outputs){.known=1,.pair=MAIN_PAIR,.raw={-9216,-9216,INT16_MIN,INT16_MIN}};
 }
 enabled=![args containsObject:@"--panel-only"]&&
   ([args containsObject:@"--oled"]||[args containsObject:@"--visual-test"]);
 for(int j=0;j<2;j++){
  NSButton *dim=[NSButton buttonWithTitle:@"Dim" target:self action:@selector(dim:)];
  dim.tag=j;dim.frame=NSMakeRect(755,254+244*j,91,32);dim.buttonType=NSButtonTypePushOnPushOff;
  dim.toolTip=@"Dim output by 12 dB / restore";dim.enabled=NO;
  dimButtons[j]=dim;[panel addSubview:dim];
  for(int side=0;side<2;side++){
   NSButton *step=[NSButton buttonWithTitle:side?@"+":@"−" target:self action:@selector(operate:)];
   step.tag=j*3+side+1;step.hidden=YES;outputStep[j][side]=step;[panel addSubview:step];
  }
 }
 toggle=[NSButton buttonWithTitle:@"Stop transfer" target:self action:@selector(pause:)];
 toggle.frame=NSMakeRect(14,414,152,32);[panel addSubview:toggle];
 light=[NSSlider sliderWithValue:70 minValue:15 maxValue:100 target:self action:@selector(refresh:)];
 light.frame=NSMakeRect(14,312,152,22);light.toolTip=@"OLED brightness";[panel addSubview:light];
 flip=[NSButton checkboxWithTitle:@"Rotate 180°" target:self action:@selector(refresh:)];
 flip.frame=NSMakeRect(14,342,152,24);[panel addSubview:flip];
 NSButton *refresh=[NSButton buttonWithTitle:@"Redraw" target:self action:@selector(refresh:)];
 refreshButton=refresh;
 refresh.frame=NSMakeRect(14,374,152,32);[panel addSubview:refresh];
 demo=[NSButton buttonWithTitle:@"Silent display test" target:self action:@selector(sweep:)];
 demo.frame=NSMakeRect(14,454,152,36);
 demo.toolTip=@"Tests the display silently for 5 seconds, then returns to live values.";
 [panel addSubview:demo];
 for(int i=0;i<3;i++){
  NSButton *button=[NSButton buttonWithTitle:@"" target:self action:@selector(monitor:)];
  button.tag=i;button.enabled=NO;
  button.frame=i==2?NSMakeRect(644,546,216,36):NSMakeRect(658,254+244*i,91,32);
  monitorButtons[i]=button;[panel addSubview:button];
 }
 [self updateMonitorButtons];
 for(int i=0;i<6;i++){
  NSButton *button=[NSButton buttonWithTitle:(@[@"Mic",@"Line",@"Inst"])[i%3] target:self action:@selector(input:)];
  button.tag=i;button.enabled=NO;button.buttonType=NSButtonTypePushOnPushOff;
  button.frame=NSMakeRect(235+186*(i/3)+52*(i%3),112,48,30);
  button.toolTip=[NSString stringWithFormat:@"Input %d · %@",i/3+1,button.title];
  inputButtons[i]=button;[panel addSubview:button];
 }
 for(int ch=0;ch<2;ch++){
  for(int i=0;i<6;i++){
   NSString *label=(@[@"−",@"+",@"HPF",@"48V",@"Ø",@"Pad"])[i];
   NSButton *b=[NSButton buttonWithTitle:label target:self action:@selector(setting:)];
   b.tag=ch*6+i;b.enabled=NO;
   if(i>=2)b.buttonType=NSButtonTypePushOnPushOff;
   b.frame=i<2?NSMakeRect(0,0,1,1):NSMakeRect(232+186*ch+82*((i-2)%2),470+38*((i-2)/2),74,32);
   if(i<2)b.hidden=YES;
   b.toolTip=[NSString stringWithFormat:@"Input %d · %@",ch+1,label];
   settings[ch][i]=b;[panel addSubview:b];
  }
 }
 inputLink=[NSButton buttonWithTitle:@"🔗 Link inputs" target:self action:@selector(toggleLink:)];
 inputLink.buttonType=NSButtonTypePushOnPushOff;
 inputLink.frame=NSMakeRect(337,552,130,30);inputLink.toolTip=@"Link gain and pan inputs 1 and 2 left and right";
 [panel addSubview:inputLink];
 for(int i=0;i<2;i++){
  directButton[i]=[NSButton buttonWithTitle:@"Direct" target:self action:@selector(directClick:)];
  directButton[i].buttonType=NSButtonTypePushOnPushOff;directButton[i].tag=i;
 }
 [self showDirect:D71Unknown connection:0];
 rotation=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(356,478,208,32) pullsDown:NO];
 press=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(356,526,208,32) pullsDown:NO];
 dawChoice=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(356,430,208,32) pullsDown:NO];
 for(int i=0;i<sizeof profiles/sizeof profiles[0];i++)[dawChoice addItemWithTitle:profiles[i].name];
 dawChoice.target=self;dawChoice.action=@selector(selectDaw:);
 [panel addSubview:dawChoice];
 for(NSPopUpButton *popup in @[rotation,press]){
  popup.target=self;popup.action=@selector(saveDaw:);
 }
 [self selectDaw:nil];
 [panel addSubview:rotation];[panel addSubview:press];
 livePermission=[NSButton buttonWithTitle:@"DAW access" target:self action:@selector(requestLive:)];
 livePermission.frame=NSMakeRect(444,388,120,32);
 livePermission.hidden=CGPreflightPostEventAccess();
 [panel addSubview:livePermission];
 peakPopup=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(294,94,94,30) pullsDown:NO];
 clipPopup=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(470,94,94,30) pullsDown:NO];
 for(NSPopUpButton *pop in @[peakPopup,clipPopup]){
  for(NSNumber *sec in @[@1,@2,@3,@5,@10])[pop addItemWithTitle:[NSString stringWithFormat:@"%@s",sec]];
  pop.target=self;pop.action=@selector(holdPopup:);[panel addSubview:pop];
 }
 [peakPopup selectItemWithTitle:@"3s"];[clipPopup selectItemWithTitle:@"1s"];
 ratePopup=[[NSPopUpButton alloc]initWithFrame:NSMakeRect(422,157,142,30) pullsDown:NO];
 for(NSNumber *rate in @[@44100,@48000,@88200,@96000,@176400,@192000]){
  [ratePopup addItemWithTitle:[NSString stringWithFormat:@"%g kHz",rate.doubleValue/1000]];
  ratePopup.lastItem.representedObject=rate;
 }
 preferredRate=[NSUserDefaults.standardUserDefaults doubleForKey:@"PreferredHz"]?:48000;
 restoreRate=[NSButton checkboxWithTitle:@"Restore when idle" target:self action:@selector(changeRestore:)];
 restoreRate.state=![NSUserDefaults.standardUserDefaults boolForKey:@"DisableRestore"];
 restoreRate.frame=NSMakeRect(240,214,320,22);[panel addSubview:restoreRate];
 clockStatus=[NSTextField labelWithString:@"Checking Core Audio…"];
 clockStatus.textColor=rgb(0xc9ced4);clockStatus.frame=NSMakeRect(240,191,324,20);
 [panel addSubview:clockStatus];
 ratePopup.autoenablesItems=NO;
 ratePopup.target=self;ratePopup.action=@selector(ratePopup:);[panel addSubview:ratePopup];
 NSArray *presetTitles=@[@"Save…",@"Open…",@"Defaults"];
 SEL presetActions[3]={@selector(savePreset:),@selector(loadPreset:),@selector(resetPreset:)};
 for(int i=0;i<3;i++){
  NSButton *b=[NSButton buttonWithTitle:presetTitles[i] target:self action:presetActions[i]];
  b.frame=NSMakeRect(240+111*i,320,102,32);presetButtons[i]=b;[panel addSubview:b];
 }
 for(int ch=0;ch<2;ch++){
  KnobView *k=[[KnobView alloc]initWithFrame:NSMakeRect(224+186*ch+40,160,90,90)];
  k->target=self;k->action=@selector(knobStep:);k->tag=ch;gainKnobs[ch]=k;[panel addSubview:k];
  KnobView *o=[[KnobView alloc]initWithFrame:NSMakeRect(707,58+244*ch+55,90,90)];
  o->target=self;o->action=@selector(knobStep:);o->tag=10+ch;outputKnobs[ch]=o;[panel addSubview:o];
 }
 for(NSView *v in panel.subviews) [v removeFromSuperview];
 for(int i=0;i<2;i++){
  gainKnobs[i].frame=NSMakeRect(42+i*88,306,36,36);
  outputKnobs[i].frame=NSMakeRect(557+i*96,272,70,70);
  gainKnobs[i].toolTip=@"Input gain · Drag vertically or scroll";
  outputKnobs[i].toolTip=@"Output level · Drag vertically or scroll";
  [panel addSubview:gainKnobs[i]];[panel addSubview:outputKnobs[i]];
 }
 [self prepareMix];[self installPreferences];
 if(!enabled){toggle.title=@"Start transfer";demo.enabled=NO;}
 [self refreshStyles];
 [window center];[window makeKeyAndOrderFront:nil];[NSApp activateIgnoringOtherApps:YES];
 activity=NSDate.timeIntervalSinceReferenceDate;
 if([NSProcessInfo.processInfo.arguments containsObject:@"--visual-test"])[self sweep:demo];
 NSTimer *timer=[NSTimer timerWithTimeInterval:0.2 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
 [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
}
#include "Restore81.h"
#include "Console.h"
-(void)selectDaw:(id)sender{
 const DawProfile *profile=&profiles[dawChoice.indexOfSelectedItem];
 LiveControls mapping=dawSettings(profile);
 [rotation removeAllItems];[rotation addItemsWithTitles:rotationTitles(profile)];
 [press removeAllItems];[press addItemWithTitle:@"Play / Stop"];
 if(profile->secondPress)[press addItemWithTitle:profile==&profiles[0]?@"Switch view":@"Record"];
 [rotation selectItemAtIndex:mapping.rotation];[press selectItemAtIndex:mapping.press];
}
-(void)saveDaw:(id)sender{
 const DawProfile *profile=&profiles[dawChoice.indexOfSelectedItem];
 NSUserDefaults *defaults=NSUserDefaults.standardUserDefaults;
 [defaults setInteger:rotation.indexOfSelectedItem forKey:[profile->bundle stringByAppendingString:@".rotation"]];
 [defaults setInteger:press.indexOfSelectedItem forKey:[profile->bundle stringByAppendingString:@".press"]];
}
-(void)performMenu:(PanelMenu)menu channel:(int)channel{
 if(!panel->online||switching)return;
 if(menu.choice==0){
  memset(panel->held,0,sizeof panel->held);
  memset(panel->clipUntil,0,sizeof panel->clipUntil);
  [panel requestRedraw];
 }else if(menu.key==16){
  if(menu.choice==4)[inputLink performClick:nil];
  else [settings[channel][menu.choice==1?2:menu.choice==2?4:5] performClick:nil];
 }else if(menu.key==2){
  const DawProfile *profile=profileForBundle(NSWorkspace.sharedWorkspace.frontmostApplication.bundleIdentifier);
  if(!profile)return;
  [dawChoice selectItemAtIndex:profile-profiles];[self selectDaw:nil];
  NSPopUpButton *popup=menu.choice==1?rotation:press;
  [popup selectItemAtIndex:(popup.indexOfSelectedItem+1)%popup.numberOfItems];
  [self saveDaw:popup];
 }else{
  int pair=menu.key==8?0:1;
  if(menu.choice==1)[monitorButtons[pair] performClick:nil];
  if(menu.choice==2)[dimButtons[pair] performClick:nil];
  if(menu.choice==3&&mono.enabled){
   [mixPair setSelectedSegment:pair];[self displayMix];[mono performClick:nil];
  }
 }
}

-(BOOL)canWriteMonitor{return mixValid&&directID&&panel->online&&directMode>=0;}
-(BOOL)canWritePreset{return NO;}
#include "Preferences.h"
#include "DirectControls.h"
-(void)knobStep:(KnobView*)sender{
 if(!panel->online)return;
 int idx=sender->tag<10?sender->tag:2+sender->tag-10;
 if(idx>=2&&(pendingMutes&(1u<<(idx-2))))return;
 int units=sender->step;
 if(knobQueue[idx]*units<0)knobQueue[idx]=0;
 // Bound delayed input changes to two protected commands.
 int limit=idx<2?8:24;
 knobQueue[idx]=MAX(-limit,MIN(limit,knobQueue[idx]+units));
 [self applyKnobQueue];
}
-(void)applyKnobQueue{
 if(!panel->online){memset(knobQueue,0,sizeof knobQueue);return;}
 if(switching)return;
 for(int idx=0;idx<4;idx++){
  if(!knobQueue[idx])continue;
  if(idx<2){
   // Coalesce queued steps into one gain command: rapid step-by-step
   // commands wedge the Forte's control endpoint.
   int pendingSteps=knobQueue[idx];knobQueue[idx]=0;
   int delta=MAX(-4,MIN(4,pendingSteps));
   int previous=inputValue(inputState,idx,GAIN);
   if(previous<0)continue;
   if(inputLink.state){
    int other=inputValue(inputState,1-idx,GAIN);
    if(other>=0)delta=MAX(-MIN(previous,other),MIN(42-MAX(previous,other),delta));
   }
   int value=MAX(0,MIN(42,previous+delta));
   if(value==previous)continue;
   if(value-previous==delta&&abs(delta)==4&&value>0&&value<42)knobQueue[idx]=pendingSteps-delta;
   [self changeChannel:idx control:GAIN previous:previous value:value];
  }else{
   int delta=MAX(-20,MIN(12,knobQueue[idx]));
   knobQueue[idx]=0;
   [self adjustOutput:idx-2 halfSteps:delta];
  }
  return;
 }
}
-(void)holdPopup:(NSPopUpButton*)sender{
 NSMenuItem *item=[NSMenuItem new];
 item.tag=sender==clipPopup?1:0;
 item.representedObject=@([sender.selectedItem.title doubleValue]);
 [self hold:item];
}
-(void)ratePopup:(NSPopUpButton*)sender{
 NSMenuItem *item=[NSMenuItem new];
 item.representedObject=sender.selectedItem.representedObject;
 [self selectRate:item];
 [self refreshRatePopup];
}
-(void)changeRestore:(NSButton*)sender{
 [NSUserDefaults.standardUserDefaults setBool:!sender.state forKey:@"DisableRestore"];
 nextRateAttempt=nextClockCheck=0;
}
-(void)refreshRatePopup{
 AudioDeviceID device=forteAudioDevice();
 Float64 rate=currentRate(device);
 NSInteger selection=-1;
 for(NSMenuItem *item in ratePopup.itemArray){
  double value=[item.representedObject doubleValue];
  item.enabled=rateSupported(device,value);
  if(value==preferredRate)selection=[ratePopup indexOfItem:item];
 }
 [ratePopup selectItemAtIndex:selection];
 ratePopup.enabled=device&&!switching;
 clockStatus.stringValue=!rate?@"Core Audio unavailable":
   [NSString stringWithFormat:@"Current  %g kHz   ·   %@",rate/1000,
    rate==preferredRate?@"In sync":restoreRate.state?@"Waiting for idle / retry":@"Manual"];
 clockStatus.textColor=rate==preferredRate?NSColor.labelColor:NSColor.systemOrangeColor;
}
-(void)checkClock:(double)now{
 if(now<nextClockCheck||busy||switching)return;
 nextClockCheck=now+3;
 if(preferences.visible)[self refreshRatePopup];
 if(!restoreRate.state||now<nextRateAttempt)return;
 AudioDeviceID device=forteAudioDevice();
 double actual=currentRate(device);
 if(!actual||actual==preferredRate||!rateSupported(device,preferredRate))return;
 [self requestRate:preferredRate device:device];
}
-(void)refreshStyles{
 [panel requestRedraw];
 [self refreshPreferenceStatus];
}
-(void)refreshPreferenceStatus{
 if(preferences.visible){
  deviceNote.stringValue=[NSString stringWithFormat:@"%@  ·  OLED %d frames",panel->state?:@"Connecting USB",panel->frames];
  BOOL ready=panel->online&&mixValid&&[self canWritePreset]&&!switching;
  for(int i=0;i<3;i++)presetButtons[i].enabled=ready;
  presetNote.stringValue=![self canWritePreset]?@"Presets are disabled in this version.":
    ready?@"Inputs, monitor mix and output levels":!panel->online?@"Connect Forte to use presets.":
    switching?@"Checking device…":@"Read the mixer from Device (⌘R) to verify routing.";
 }
}
-(void)requestLive:(id)sender{
 livePermission.hidden=CGRequestPostEventAccess();
}
-(void)prepareMix {
  mixStatus=[NSTextField labelWithString:@""];
  mixPair=[NSSegmentedControl segmentedControlWithLabels:@[@"Speakers",@"Headphones"] trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(selectMix:)];
  mixPair.selectedSegment=0;
  mono=[NSButton checkboxWithTitle:@"Mono" target:self action:@selector(toggleMono:)];
  for(int i=0;i<6;i++){
   mixSources[i]=[NSTextField labelWithString:@""];
   mixLevel[i]=[NSSlider sliderWithValue:-128 minValue:-128 maxValue:0 target:self action:@selector(editMix:)];
   mixPan[i]=[NSSlider sliderWithValue:0 minValue:-1 maxValue:1 target:self action:@selector(editMix:)];
   mixLevel[i].tag=i;mixPan[i].tag=i;
   for(NSSlider *slider in @[mixLevel[i],mixPan[i]]){
    slider.continuous=NO;slider.enabled=NO;

   }
   mixMute[i]=[NSButton buttonWithTitle:@"M" target:self action:@selector(mixSwitch:)];
   mixSolo[i]=[NSButton buttonWithTitle:@"S" target:self action:@selector(mixSwitch:)];
   for(NSButton *button in @[mixMute[i],mixSolo[i]]){
    button.tag=i;button.buttonType=NSButtonTypePushOnPushOff;
    button.enabled=NO;
   }
   if(i%2==0){
    NSButton *link=[NSButton checkboxWithTitle:@"Link" target:self action:@selector(selectMix:)];
    link.enabled=NO;
    mixLink[i/2]=link;
   }
  }
}
-(void)openMixer:(id)sender{
 [self displayMix];
 if(panel->online&&!switching)[self readMix:nil];
 else if(!panel->online)reloadMix=YES;
}
-(void)selectMix:(id)sender{
 int pair=(int)mixPair.selectedSegment;
 for(int j=0;j<3;j++)if(sender==mixLink[j]){
  if(mixLink[j].state)linkedMix[pair]|=1u<<j;
  else linkedMix[pair]&=~(1u<<j);
  [self remember72];
 }
 [self displayMix];
}
-(void)displayMix{
 BOOL offline=!panel->online;
 if(offline)mixStatus.stringValue=@"Panel offline · Reconnect to read the monitor mix. Audio may still be active.";
 else if(!mixValid&&!switching&&![mixStatus.stringValue hasPrefix:@"Read failed"])
  mixStatus.stringValue=@"Read the device to load its routing and levels.";
 mixStatus.textColor=rgb(mixValid?0x65dba1:0xffc46a);


 NSArray *names=@[@"DAW 1",@"DAW 2",@"DAW 3",@"DAW 4",@"Input 1",@"Input 2"];
 int pair=(int)mixPair.selectedSegment;
 for(int i=0;i<6;i++){
  int source=matrix.route[i];
  mixSources[i].stringValue=!mixValid?[NSString stringWithFormat:@"Slot %d",i+1]:source<0?@"Unrouted":names[source];
  int left=mixState.base.gain[i][pair*2],right=mixState.base.gain[i][pair*2+1];
  BOOL linked=(linkedMix[pair]>>(i/2))&1;
  mixLink[i/2].state=linked;
  if(linked){
   left=mixState.base.gain[i&~1][pair*2];
   right=mixState.base.gain[i|1][pair*2+1];
  }
  int peak=MAX(left,right);
  BOOL active=panel->online&&mixValid&&source>=0&&!switching&&[self canWriteMonitor];
  mixLevel[i].enabled=active;mixPan[i].enabled=active&&peak!=INT16_MIN;
  double pan=0;
  if(mixValid&&i>=4){
   if(linked){
    // Balance the two input faders without changing their individual pans.
    int a=inputFader(mixState.base.gain[4]+2*pair,&pan);
    int b=inputFader(mixState.base.gain[5]+2*pair,&pan);
    peak=MAX(a,b);
    pan=fmin(1,fmax(-1,(b-a)/(60.*256)));
   }else peak=inputFader(mixState.base.gain[i]+2*pair,&pan);
   mixPan[i].enabled=active&&peak!=INT16_MIN;
  }else if(mixValid)pan=balanceOf(&mixState.base,i,pair,linked);
  mixLevel[i].doubleValue=mixValid?peak/256.:-128;
  mixPan[i].doubleValue=pan;
  mixMute[i].enabled=mixSolo[i].enabled=active;
  mixMute[i].state=mixValid&&((mixState.mute[pair]>>i)&1);
  mixSolo[i].state=mixValid&&((mixState.solo[pair]>>i)&1);
  mixLink[i/2].enabled=active&&matrix.route[i^1]>=0;
  if(!mixLink[i/2].enabled&&!switching)mixLink[i/2].state=0;
 }

 mixPair.enabled=!switching;
 mono.enabled=[self editableMix];
 mono.state=mixValid?((mixState.mono>>pair)&1):0;
 // Mixer reads hold the output controls until the USB queue is ready.
 [self updateMonitorButtons];
}
-(void)toggleMono:(NSButton*)sender{
 if(!mono.enabled)return;
 MixState desired=mixState;
 desired.mono^=1u<<mixPair.selectedSegment;
 [self applyMixState:desired read:NO];
}
-(void)readMix:(id)sender{
 if(!panel->online){reloadMix=YES;[self refresh:refreshButton];return;}
 [self applyMixState:mixState read:YES];
}
-(void)mixSwitch:(NSButton*)sender{
 if(!mixValid||switching||![self canWriteMonitor])return;
 int i=(int)sender.tag,pair=(int)mixPair.selectedSegment;
 MixState desired=mixState;
 unsigned mask=mixLink[i/2].state?3u<<(i&~1):1u<<i;
 unsigned *bits=sender==mixMute[i]?desired.mute:desired.solo;
 bits[pair]=sender.state?bits[pair]|mask:bits[pair]&~mask;
 [self applyMixState:desired read:NO];
}
-(void)editMix:(NSSlider*)sender{
 if(!mixValid||switching||![self canWriteMonitor])return;
 int i=(int)sender.tag,pair=(int)mixPair.selectedSegment;
 MixState desired=mixState;
 BOOL linked=mixLink[i/2].state;
 int peak=(int)lrint(mixLevel[i].doubleValue*256);
 double pan=mixPan[i].doubleValue;
 if(i<4)setBalance(&desired.base,i,pair,linked,peak,pan);
 else if(!linked)inputPanGains(desired.base.gain[i]+2*pair,peak,pan);
 else for(int j=0;j<2;j++){
  int16_t *g=desired.base.gain[4+j]+2*pair;
  double channelPan;
  if(inputFader(g,&channelPan)==INT16_MIN)
   channelPan=(directMode&D71Link)?(j?1:-1):0;
  inputPanGains(g,panLevel(peak,j?-pan:pan),channelPan);
 }
 [self applyMixState:desired read:NO];
}
#include "Mixer72Controls.h"
-(void)hold:(NSMenuItem*)sender{
 double seconds=[sender.representedObject doubleValue];
 if(sender.tag)panel->clipSeconds=seconds;
 else panel->peakSeconds=seconds;
 for(NSMenuItem *item in sender.menu.itemArray)item.state=item==sender;
 [panel updatePeaksAt:NSProcessInfo.processInfo.systemUptime reset:YES];
 [panel requestRedraw];
}
-(BOOL)capturePreset:(Preset*)preset{
 if(!panel->online||switching||!mixValid||![self canWritePreset]){
  [self openMixer:nil];
  mixStatus.stringValue=mixValid?@"Read-only mix · preset unavailable":@"Read the mix from the device first.";
  return NO;
 }
 *preset=(Preset){.mix=mixState};
 preset->inputLink=inputLink.state;
 preset->links[0]=linkedMix[0];preset->links[1]=linkedMix[1];
 preset->dimMask=panel->current.dimMask;preset->savedMask=panel->current.savedMask;
 memcpy(preset->saved,panel->current.saved,sizeof preset->saved);
 memcpy(preset->output,panel->current.raw,sizeof preset->output);
 for(int ch=0;ch<2;ch++)for(int i=0;i<6;i++)
  preset->input[ch][i]=inputValue(inputState,ch,GAIN+i);
 return validPreset(preset);
}
-(void)menuNeedsUpdate:(NSMenu*)menu{
 AudioDeviceID device=forteAudioDevice();
 Float64 current=currentRate(device);
 for(NSMenuItem *item in menu.itemArray){
  double rate=[item.representedObject doubleValue];
  item.state=rate==current;
  item.enabled=panel->online&&!switching&&rateSupported(device,rate);
 }
}
-(void)selectRate:(NSMenuItem*)sender{
 if(switching)return;
 double hz=[sender.representedObject doubleValue];
 AudioDeviceID device=forteAudioDevice();
 if(!rateSupported(device,hz))return;
 preferredRate=hz;
 [NSUserDefaults.standardUserDefaults setDouble:hz forKey:@"PreferredHz"];
 if(currentRate(device)!=hz)[self requestRate:hz device:device];
}
-(void)requestRate:(double)hz device:(AudioDeviceID)device{
 switching=YES;
 dispatch_async(queue,^{
  OSStatus err=changeRate(device,hz);
  dispatch_async(dispatch_get_main_queue(),^{
   self->switching=NO;
   self->nextRateAttempt=NSDate.timeIntervalSinceReferenceDate+(err==kAudioHardwareIllegalOperationError?6:30);
   if(!err){
    NSLog(@"Forte clock confirmed %.0f",hz);
    self->mixValid=NO;
    [self displayMix];
   }
   [self refreshRatePopup];
   if(err&&!self->restoreRate.state)self->clockStatus.stringValue=[self->clockStatus.stringValue stringByAppendingString:@"\nStop audio and retry"];
  });
 });
}
-(void)savePreset:(id)sender{
 Preset preset;
 if(![self capturePreset:&preset])return;
 NSSavePanel *dialog=[NSSavePanel savePanel];
 dialog.nameFieldStringValue=@"Forte.forte";
 if([dialog runModal]!=NSModalResponseOK)return;
 NSError *error=nil;
 if(![encodePreset(preset) writeToURL:dialog.URL options:NSDataWritingAtomic error:&error])
  [[NSAlert alertWithError:error] runModal];
}
-(void)loadPreset:(id)sender{
 NSOpenPanel *dialog=[NSOpenPanel openPanel];
 if([dialog runModal]!=NSModalResponseOK)return;
 Preset preset;
 NSData *data=[NSData dataWithContentsOfURL:dialog.URL];
 if(!decodePreset(data,&preset)&&!decodeLegacy(data,&preset)){
  NSAlert *alert=[NSAlert new];alert.messageText=@"Unsupported preset format.";
  [alert runModal];return;
 }
 [self applyPreset:preset];
}
-(void)resetPreset:(id)sender{
 Preset preset;
 if(![self capturePreset:&preset])return;
 preset.mix=(MixState){.base=matrix};
 preset.inputLink=preset.dimMask=preset.savedMask=0;
 preset.links[0]=preset.links[1]=0;
 memset(preset.input,0,sizeof preset.input);
 for(int i=0;i<2;i++)preset.input[i][SOURCE-GAIN]=LINE;
 for(int j=0;j<4;j++)preset.output[j]=-30*256;
 for(int i=0;i<6;i++)for(int j=0;j<4;j++){
  int source=matrix.route[i];
  preset.mix.base.gain[i][j]=source<0||((source%2)!=(j%2))?INT16_MIN:0;
 }
 [self applyPreset:preset];
}
-(void)applyPreset:(Preset)preset{
 if(![self canWritePreset])return;
 if(!panel->online||switching)return;
 NSAlert *alert=[NSAlert new];
 alert.messageText=@"Change inputs, mix, and output levels?";
 alert.informativeText=[NSString stringWithFormat:@"Speakers %.1f / %.1f dB · Headphones %.1f / %.1f dB\nRestore stops if 48V is on.",preset.output[0]/256.,preset.output[1]/256.,preset.output[2]/256.,preset.output[3]/256.];
 [alert addButtonWithTitle:@"Cancel"];[alert addButtonWithTitle:@"Apply"];
 if([alert runModal]!=NSAlertSecondButtonReturn||!panel->online||switching)return;
 switching=YES;
 dispatch_async(queue,^{
  Matrix actual={0};
  IOReturn err=self->dev&&self->owned?restorePreset(self->dev,&preset,&self->out,&actual):kIOReturnNoDevice;
  if(err&&!self->out.known){
   self->confirmed=(Outputs){.known=1,.pair=MAIN_PAIR,.raw={INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN}};
   err=kIOReturnIOError;
  }
  if(!err)self->confirmed=self->out;
  else if(err!=kIOReturnNotPermitted&&err!=kIOReturnNotReady){self->owned=NO;[self disconnectPanel];}
  dispatch_async(dispatch_get_main_queue(),^{
   self->switching=NO;self->mixValid=!err;
   if(!err){
    self->matrix=actual;self->mixState=preset.mix;self->inputLink.state=preset.inputLink;
    self->linkedMix[0]=preset.links[0];self->linkedMix[1]=preset.links[1];
   }
   else{
    if(err!=kIOReturnNotPermitted&&err!=kIOReturnNotReady)[self pauseForTimeout];
    NSAlert *failure=[NSAlert new];failure.messageText=@"Preset apply stopped";
    failure.informativeText=@"Check 48V, device connection, mixer paths, and output levels. A partial restore may have muted outputs.";
    [failure runModal];
   }
   [self displayMix];
  });
 });
}
// All device operations run on the same queue, including shutdown.
-(void)disconnectPanel{
 if(dev){
  if(owned){
   IOReturn released=panelCommand(dev,0x15,1);
   if(released)NSLog(@"Forte release %08x",released);
   panelCommand(dev,5,0xff);
  }
  if(usbOpened){
   IOReturn closed=(*dev)->USBDeviceClose(dev);
   usbOpened=NO;
   NSLog(@"Forte USBDeviceClose result=%08x",closed);
  }
  (*dev)->Release(dev);
 }
 if(panelActivity){
  [NSProcessInfo.processInfo endActivity:panelActivity];
  panelActivity=nil;
 }
 owned=NO;dev=NULL;valid=NO;
}
-(void)applicationWillTerminate:(NSNotification*)note{
 [analysis shutdown];
 dispatch_sync(queue,^{
  NSUserDefaults *prefs=NSUserDefaults.standardUserDefaults;
  [prefs removeObjectForKey:@"LastDimOutputs"];
  Outputs o=self->confirmed;
  if(self->dev&&self->owned&&o.known&&o.dimMask&&[self->outputConnection isEqual:dimConnection()]){
   [prefs setObject:@[self->outputConnection,@(o.dimMask),@(o.raw[0]),@(o.raw[1]),@(o.raw[2]),@(o.raw[3])] forKey:@"LastDimOutputs"];
  }
  [self disconnectPanel];
 });
}
-(void)showOutputNotice:(NSString*)text {
 outputNotice=text;
 NSUInteger revision=++noticeRevision;
 [panel requestRedraw];
 if(!text)return;
 dispatch_after(dispatch_time(DISPATCH_TIME_NOW,5*NSEC_PER_SEC),dispatch_get_main_queue(),^{
  if(revision==self->noticeRevision){self->outputNotice=nil;[self->panel requestRedraw];}
 });
}
-(NSString*)switchOutputTitle {
 Outputs o=panel->current;
 int target=muted(&o,0)?0:muted(&o,1)?1:o.pair==MAIN_PAIR?1:0;
 NSString *level=[self unmuteTarget:target]?:[self outputLevelText:target];
 if(![level hasSuffix:@" dB"])level=[level stringByAppendingString:@" dB"];
 return [NSString stringWithFormat:@"Switch to %@ · %@",target?@"Headphones":@"Speakers",level];
}
-(BOOL)validateMenuItem:(NSMenuItem*)item {
 if(item.action!=@selector(switchOutput:))return YES;
 BOOL ready=monitorButtons[2].enabled&&panel->online&&!switching&&
   !(muted(&panel->current,0)&&muted(&panel->current,1));
 item.title=ready?[self switchOutputTitle]:@"Switch output";
 return ready;
}
-(void)updateMonitorButtons{
 Outputs o=panel->current;
 for(int i=0;i<2;i++){
  dimButtons[i].state=(o.dimMask>>i)&1;
  dimButtons[i].enabled=panel->online&&!switching&&!muted(&o,i);
  BOOL off=muted(&o,i);
  NSString *action=!off?@"Mute":(o.savedMask&(1<<i))?@"Restore":@"On −36 dB";
  monitorButtons[i].title=action;
  monitorButtons[i].enabled=panel->online&&!switching;
 }
 BOOL canSwap=panel->online&&!switching&&(!muted(&o,0)||!muted(&o,1));
 monitorButtons[2].enabled=canSwap;
 monitorButtons[2].title=canSwap?[self switchOutputTitle]:@"Switch output";
 [self refreshStyles];
}
-(void)dim:(NSButton*)sender{
 if(!panel->online||switching)return;
 int pair=(int)sender.tag;
 switching=YES;[self updateMonitorButtons];
 dispatch_async(queue,^{
  IOReturn err=self->dev&&self->owned?dimOutput(self->dev,&self->out,pair):kIOReturnNoDevice;
  if(!err)self->confirmed=self->out;
  else if(err!=kIOReturnNotReady){self->owned=NO;[self disconnectPanel];}
  Outputs current=self->out;
  dispatch_async(dispatch_get_main_queue(),^{
   self->switching=NO;
   if(err&&err!=kIOReturnNotReady)[self pauseForTimeout];
   else {
    self->panel->current=current;
    [self showOutputNotice:err?[NSString stringWithFormat:@"%@ · Dim not applied · Check level",pair?@"Headphones":@"Speakers"]:nil];
   }
   [self updateMonitorButtons];[self->panel requestRedraw];
  });
 });
}
-(void)showInputs:(const UInt16*)packet{
 if(packet!=inputState)for(int ch=0;ch<2;ch++)
  [panel animateGain:ch from:panel->modes[ch]<0?-1:inputValue(inputState,ch,GAIN) to:packet?inputValue(packet,ch,GAIN):-1];
 if(packet&&packet!=inputState)memcpy(inputState,packet,sizeof inputState);
 if(!packet)memset(inputState,0,sizeof inputState);
 for(int ch=0;ch<2;ch++){
  int mode=panel->online&&packet?inputMode(packet,ch):-1;
  panel->modes[ch]=mode;
  for(int i=0;i<6;i++){
   NSButton *b=settings[ch][i];
   int value=inputValue(inputState,ch,i<2?GAIN:HPF+i-2);
   b.enabled=mode>=0&&!switching&&value>=0;
   if(i<2)b.enabled=b.enabled&&(i?value<42:value>0);
   else b.state=value==1&&mode>=0?NSControlStateValueOn:NSControlStateValueOff;
   if(i==3&&value==0)b.enabled=b.enabled&&mode==MIC&&(((UInt8*)inputState)[23]&1);
  }
  for(int i=0;i<3;i++){
   NSButton *button=inputButtons[ch*3+i];
   button.state=i==mode?NSControlStateValueOn:NSControlStateValueOff;
   button.enabled=mode>=0&&!switching;
  }
 }
 [self refreshPreferenceStatus];
}
-(void)setting:(NSButton*)sender{
 int channel=(int)sender.tag/6,index=(int)sender.tag%6;
 int control=index<2?GAIN:HPF+index-2;
 int previous=inputValue(inputState,channel,control);
 int value=index<2?previous+(index?1:-1):!previous;
 [self showInputs:inputState];
 [panel requestRedraw];
 if(control==PHANTOM&&value){
  NSAlert *alert=[NSAlert new];
  alert.messageText=[NSString stringWithFormat:@"Turn on 48V for input %d?",channel+1];
  alert.informativeText=@"Only turn this on for a microphone that needs phantom power.";
  [alert addButtonWithTitle:@"Cancel"];[alert addButtonWithTitle:@"Turn on 48V"];
  if([alert runModal]!=NSAlertSecondButtonReturn)return;
 }
 [self changeChannel:channel control:control previous:previous value:value];
}
-(void)input:(NSButton*)sender{
 int channel=(int)sender.tag/3,mode=(int)sender.tag%3;
 int previous=panel->modes[channel];
 sender.state=previous==mode?NSControlStateValueOn:NSControlStateValueOff;
 [self changeChannel:channel control:SOURCE previous:previous value:mode];
}
-(void)changeChannel:(int)channel control:(int)control previous:(int)previous value:(int)mode{
 if(switching||!panel->online||previous==mode||previous<0)return;
 BOOL linked=control==GAIN&&inputLink.state;
 switching=YES;
 for(int i=0;i<6;i++)inputButtons[i].enabled=NO;
 dispatch_async(queue,^{
  UInt16 status[18]={0};
  IOReturn err=self->dev&&self->owned?(linked?linkedGain(self->dev,channel,previous,mode,status):setInput(self->dev,channel,control,previous,mode,status)):kIOReturnNoDevice;
  NSLog(@"Forte input %d requested=%d readback=%d result=%08x",channel+1,mode,inputValue(status,channel,control),err);
  BOOL failed=err&&err!=kIOReturnNotReady&&err!=kIOReturnNotPermitted;
  if(failed){self->owned=NO;[self disconnectPanel];}
  NSData *data=[NSData dataWithBytes:status length:sizeof status];
  dispatch_async(dispatch_get_main_queue(),^{
   if(err)memset(self->knobQueue,0,sizeof self->knobQueue);
   dispatch_after(dispatch_time(DISPATCH_TIME_NOW,200*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
    self->switching=NO;
    [self applyKnobQueue];
   });
   if(failed)[self pauseForTimeout];
   else{
    [self showInputs:data.bytes];
    [self stopMeterMotion];
    memcpy(self->panel->samples,data.bytes,data.length);
    [self->panel requestRedraw];
    if(err){
     self->panel->state=err==kIOReturnNotPermitted?@"48V on · change held":@"Input change unconfirmed";
     [self->panel requestRedraw];
    }
   }
  });
 });
}
-(void)deferMute:(int)pair {
 if(muted(&panel->current,pair)){
  [self showOutputNotice:@"Unmute not applied · Wait for level update"];
  return;
 }
 knobQueue[pair+2]=0;
 pendingMutes|=1u<<pair;
 [self showOutputNotice:pendingMutes==3?@"Both outputs · Mute pending":
    pair?@"Headphones · Mute pending":@"Speakers · Mute pending"];
}
-(void)sendPendingMute {
 // The level command has settled. Only submit a mute if still audible.
 for(int pair=0;pair<2;pair++){
  if(!(pendingMutes&(1u<<pair)))continue;
  if(muted(&panel->current,pair)){pendingMutes&=~(1u<<pair);continue;}
  [self monitor:monitorButtons[pair]];
  return;
 }
 [self showOutputNotice:nil];
 [self applyKnobQueue];
}
-(void)monitor:(NSButton*)sender{
 if(!panel->online||switching||!sender.enabled)return;
 switching=YES;[self updateMonitorButtons];
 int action=(int)sender.tag;
 Outputs displayed=panel->current;
 dispatch_async(queue,^{
  self->dial.pending=0;
  int err=!self->dev||!self->owned||displayed.pair!=self->out.pair||memcmp(displayed.raw,self->out.raw,sizeof displayed.raw)
    ?kIOReturnNotReady:monitorAction(self->dev,&self->out,action);
  if(!err&&action==2)err=selectOutput(self->dev,&self->out,muted(&self->out,0)?1:0);
  if(!err){self->confirmed=self->out;if(action==2)self->panelMode=0;}
  else if(err!=kIOReturnNotReady){self->owned=NO;[self disconnectPanel];}
  NSLog(@"Forte monitor action=%d raw=%d,%d,%d,%d result=%08x",action,self->out.raw[0],self->out.raw[1],self->out.raw[2],self->out.raw[3],err);
  Outputs current=self->out;
  dispatch_async(dispatch_get_main_queue(),^{
   self->switching=NO;
   if(err&&err!=kIOReturnNotReady)[self pauseForTimeout];
   else {
    self->panel->current=current;
    NSString *notice=nil;
    if(err){
     if(action==2)notice=@"Output switch not applied · Check levels";
     else notice=[NSString stringWithFormat:@"%@ · %@ not applied · Check level",
       action?@"Headphones":@"Speakers",muted(&displayed,action)?@"Unmute":@"Mute"];
    }
    [self showOutputNotice:notice];
   }
   [self updateMonitorButtons];[self->panel requestRedraw];
   if(self->pendingMutes){
    if(err){
     if(self->pendingMutes==3)[self showOutputNotice:@"Mute requests stopped · Check both outputs"];
     self->pendingMutes=0;
     memset(self->knobQueue,0,sizeof self->knobQueue);
    }else{
     self->pendingMutes&=~(1u<<action);
     [self sendPendingMute];
    }
   }
  });
 });
}
-(void)pauseForTimeout{
 pendingMutes=0;adjustingLevel=NO;
 [self showOutputNotice:nil];
 mixValid=NO;
 if(!pausedForFault){
  faults=MIN(faults+1,3);
  if(faults>=3){
   failedAttachment=attachmentID();
   scheduleProbe(&recovery,NSProcessInfo.processInfo.systemUptime,0);
  }
  retry=NSDate.timeIntervalSinceReferenceDate+(faults==1?5:faults==2?20:2);
 }
 pausedForFault=YES;memset(knobQueue,0,sizeof knobQueue);
 enabled=NO;toggle.title=@"Start transfer";toggle.enabled=NO;
 demo.enabled=NO;restore=NO;
 refreshButton.title=@"Reconnect";
 [self showDirect:D71Unknown connection:0];
 panel->online=NO;panel->state=faults>=3?@"Panel offline":@"Retry pending";
 [self showInputs:NULL];
 [self updateMonitorButtons];
 [self displayMix];
 [panel requestRedraw];
}
-(void)operate:(NSButton*)sender{
 if(!panel->online||switching)return;
 int action=(int)sender.tag%3;
 [self adjustOutput:(int)sender.tag/3 halfSteps:action==1?-1:action==2?1:0];
}
-(void)adjustOutput:(int)pair halfSteps:(int)action{
 switching=YES;adjustingLevel=YES;
 activity=NSDate.timeIntervalSinceReferenceDate;
 dispatch_async(queue,^{
  if(!self->dev||!self->owned){
   dispatch_async(dispatch_get_main_queue(),^{
    self->switching=self->adjustingLevel=NO;
    if(self->pendingMutes)[self showOutputNotice:@"Mute not applied · Check connection"];
    self->pendingMutes=0;memset(self->knobQueue,0,sizeof self->knobQueue);
   });
   return;
  }
  self->dial.pending=0;
  self->panelMode=0;self->pendingGain=0;
  int err=self->out.pair==pair?0:selectOutput(self->dev,&self->out,pair);
  if(!err&&action)err=nudgeHalf(self->dev,&self->out,action);
  NSLog(@"Forte UI pair=%d halfSteps=%d result=%08x",pair,action,err);
  if(!err)self->confirmed=self->out;
  Outputs adjusted=self->out;
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW,300*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
   self->switching=self->adjustingLevel=NO;
   if(err||!self->panel->online){
    if(self->pendingMutes)[self showOutputNotice:@"Mute not applied · Check connection"];
    self->pendingMutes=0;memset(self->knobQueue,0,sizeof self->knobQueue);
    return;
   }
   self->panel->current=adjusted;
   [self updateMonitorButtons];
   if(self->pendingMutes)[self sendPendingMute];
   else [self applyKnobQueue];
  });
  if(err){
   self->owned=NO;[self disconnectPanel];
   if(err==kIOUSBTransactionTimeout||err==kIOReturnNotResponding||err==kIOReturnTimeout)
    dispatch_async(dispatch_get_main_queue(),^{[self pauseForTimeout];});
  }
  self->drawing=NO;self->valid=NO;
 });
}
-(void)refresh:(id)sender{
 if(!panel->online&&sender==refreshButton){
  if(busy)return;
  refreshButton.enabled=NO;
  pausedForFault=NO;faults=0;retry=0;
  recovery=(RecoveryProbe){0};
  refreshButton.title=@"Redraw";
  toggle.enabled=NO;
 }
 activity=NSDate.timeIntervalSinceReferenceDate;
 dispatch_async(queue,^{self->drawing=NO;self->valid=NO;});
}
-(void)sweep:(id)sender{
 if(!enabled||restore||busy){if(busy&&!restore&&enabled)[self performSelector:@selector(sweep:) withObject:nil afterDelay:0.025];return;}
 demoCount=0; restore=YES; demo.enabled=NO; toggle.enabled=NO;
 sweepEnd=NSProcessInfo.processInfo.systemUptime+5;
 [self refresh:nil];
}
-(void)pause:(id)sender{
 enabled=!enabled;demo.enabled=enabled;toggle.title=enabled?@"Stop transfer":@"Start transfer";[self refresh:nil];
}
-(void)probeOfflineStatus{
 busy=YES;
 dispatch_async(queue,^{
  IOReturn result=probeStatusOnly();
  NSLog(@"Forte recovery probe result=%08x",result);
  dispatch_async(dispatch_get_main_queue(),^{
   self->busy=NO;
   scheduleProbe(&self->recovery,NSProcessInfo.processInfo.systemUptime,result==kIOReturnSuccess);
   self->retry=result?NSDate.timeIntervalSinceReferenceDate+2:0;
  });
 });
}
-(void)tick:(NSTimer*)timer{
 double now=NSDate.timeIntervalSinceReferenceDate;
 if(!(pausedForFault&&faults>=3))[self checkClock:now];
 if(busy||switching||retry>now)return;
 if(pausedForFault){
  if(faults>=3){
   uint64_t current=attachmentID();
   double uptime=NSProcessInfo.processInfo.systemUptime;
   ProbeAction action=probeAction(&recovery,uptime,current,failedAttachment);
   if(action==ProbeWait){
    retry=now+(current?MIN(2.0,recovery.due-uptime):2.0);
    return;
   }
   if(action==ProbeRead){[self probeOfflineStatus];return;}
   faults=0;
  }
  pausedForFault=NO;
 }
 // Keep the encoder responsive on the foreground panel and during audio.
 if(!enabled&&panel->online&&now-activity>30&&!NSApp.active){
  if(now<nextPoll)return;
  nextPoll=now+0.18;
 }
 busy=YES; BOOL send=enabled,rotate=flip.state==NSControlStateValueOn;
 double elapsed=5+NSProcessInfo.processInfo.systemUptime-sweepEnd;
 BOOL testing=restore&&elapsed<5,finish=restore&&!testing;
 BOOL linked=inputLink.state;

 int level=light.intValue; double active=activity;
 dispatch_async(queue,^{
  const char *stage="status";
  BOOL fresh=!self->dev;
  if(fresh){
   self->dev=connectForte();
   if(self->dev){
    // Like ForteDaemon, continue with control requests if ordinary open fails.
    IOReturn opened=(*self->dev)->USBDeviceOpen(self->dev);
    self->usbOpened=(opened==kIOReturnSuccess);
    NSLog(@"Forte USBDeviceOpen result=%08x",opened);
   }
  }
  UInt16 s[18]={0};int e=self->dev?statusForte(self->dev,s):kIOReturnNoDevice;
  BOOL firstOpen=fresh&&self->dev&&!self->startupChecked;
  if(firstOpen)self->startupChecked=YES;
  if(fresh&&!e){
   self->hardwareMenu=(PanelMenu){0};
   self->panelMode=0;self->wasPressed=NO;self->pendingGain=0;
   self->drawing=NO;self->valid=NO;self->lastDraw=0;
   self->dial=(Dial){0};
   self->out=(Outputs){.pair=NO_PAIR};
   stage="panel-open";e=panelCommand(self->dev,0x13,1);
   if(!e){
    self->owned=YES;
    usleep(1000000);
    stage="panel-status";e=statusForte(self->dev,s);
    if(!e){stage="read-gains";e=readAll(self->dev,self->out.raw);}
    if(!e){stage="guard";e=guardReconnect(self->dev,&self->confirmed,&self->out);}
    if(!e){
     self->out.known=1;
     int selected=self->confirmed.known?self->confirmed.pair:MAIN_PAIR;
     stage="select";e=selectOutput(self->dev,&self->out,selected);
    }
    if(!e)self->outputConnection=dimConnection();
    if(!e&&firstOpen&&!self->confirmed.known){
     // DIM is relative. Restore only the flag, never infer it from a level.
     NSUserDefaults *prefs=NSUserDefaults.standardUserDefaults;
     NSArray *saved=[prefs arrayForKey:@"LastDimOutputs"];
     [prefs removeObjectForKey:@"LastDimOutputs"];
     if(saved.count==6&&[self->outputConnection isEqual:saved[0]]&&[saved[1] isKindOfClass:NSNumber.class]){
      for(int pair=0;pair<2;pair++){
       int k=2*pair;int16_t *v=self->out.raw+k;
       if(v[0]==INT16_MIN||v[1]==INT16_MIN||v[0]>-3072||v[1]>-3072)continue;
       if([@(v[0]) isEqual:saved[k+2]]&&[@(v[1]) isEqual:saved[k+3]])
        self->out.dimMask|=[saved[1] intValue]&(1<<pair);
      }
     }
    }
    if(!e&&firstOpen){
     stage="startup-main";
     e=syncStartupMain(self->dev,self->confirmed.known,self->out.raw);
    }
    self->readTime=now;
   }
   if(!e){
    self->panelActivity=[NSProcessInfo.processInfo beginActivityWithOptions:NSActivityUserInitiatedAllowingIdleSystemSleep reason:@"Forte front panel USB input"];
    memset(self->peaks,0,sizeof self->peaks);self->firstReport=YES;self->pollCount=0;self->worstGap=0;
    self->intervalStart=self->priorTick=NSProcessInfo.processInfo.systemUptime;
   }
   NSLog(@"Forte panel ready=%08x gain=%d,%d,%d,%d",e,self->out.raw[0],self->out.raw[1],self->out.raw[2],self->out.raw[3]);
   if(!e)NSLog(@"Forte sources %d,%d",inputMode(s,0),inputMode(s,1));
  }
  BOOL touched=NO;
  if(!fresh&&!e){
   double t=NSProcessInfo.processInfo.systemUptime;
   if(self->trace){
    UInt8 *keys=(UInt8*)s+20;
    if(memcmp(keys,self->lastKeys,4)){
     NSLog(@"Forte keys %02x %02x %02x %02x",keys[0],keys[1],keys[2],keys[3]);
     memcpy(self->lastKeys,keys,4);
    }
    for(int i=0;i<2;i++)self->inputPeaks[i]=MAX(self->inputPeaks[i],s[i]);
    UInt16 *p=self->peaks;
    for(int i=0;i<8;i++)p[i]=MAX(p[i],s[i+2]);
    if(t-self->peakStart>=0.25){
     if(MAX(self->inputPeaks[0],self->inputPeaks[1])>=16)
      NSLog(@"Forte input L=%.1f R=%.1f",db(self->inputPeaks[0]),db(self->inputPeaks[1]));
     memset(self->inputPeaks,0,sizeof self->inputPeaks);
     if(MAX(MAX(p[0],p[1]),MAX(p[2],p[3]))>32)
      NSLog(@"Forte peaks USB=%u,%u,%u,%u MAIN=%u,%u HP=%u,%u hpGain=%d,%d",p[0],p[1],p[2],p[3],p[4],p[5],p[6],p[7],self->out.raw[2],self->out.raw[3]);
     memset(p,0,sizeof self->peaks);self->peakStart=t;
    }
   }
   self->worstGap=fmax(self->worstGap,t-self->priorTick);
   self->priorTick=t;
   self->pollCount++;
   if(t-self->intervalStart>=30 || (self->firstReport && t-self->intervalStart>=5)){
    NSLog(@"Forte polling %.1f Hz gap %.1f ms touch=%d turn=%d",self->pollCount/(t-self->intervalStart),self->worstGap*1000,self->out.touches,self->out.turns);
    self->firstReport=NO;self->pollCount=0;self->intervalStart=t;self->worstGap=0;
   }
   UInt8 *b=(UInt8*)s;
   if(b[20]||b[21]||b[22])self->lastPanelActivity=t;
   int key=b[22]&0x1e;
   if(key==16&&self->panelMode==1&&t-self->lastInputTouch<0.35)key=0;
   if(key&&key!=self->out.previous){
    if(key==16&&t-self->lastInputTouch>0.35){
     self->inputChannel=self->panelMode==1?1-self->inputChannel:0;
     self->lastInputTouch=t;
    }
    self->panelMode=key==2?2:key==16?1:0;
    self->pendingGain=0;
    self->live.lastTurn=0;
   }
   BOOL pressed=b[21]!=0;
   int gesture=menuGesture(&self->hardwareMenu,b[22]&0x1e,(int8_t)b[20],pressed&&!self->wasPressed,t);
   if(gesture){
    self->pendingGain=0;self->dial.pending=0;b[20]=0;
    if(gesture==2){
     PanelMenu selected=self->hardwareMenu;
     int channel=self->inputChannel;
     dispatch_async(dispatch_get_main_queue(),^{[self performMenu:selected channel:channel];});
    }
   }
   if(self->panelMode==1){
    int channel=self->inputChannel;
    int gain=inputValue(s,channel,GAIN);
    self->pendingGain=MAX(-4,MIN(4,self->pendingGain+(int8_t)b[20]));
    if(gain>=0&&self->pendingGain&&t-self->lastInputTurn>=0.3){
     int target=MAX(0,MIN(42,gain+self->pendingGain));
     self->pendingGain=0;self->lastInputTurn=t;
     if(target!=gain){
      UInt16 readback[18]={0};
      stage="input-gain";e=linked?linkedGain(self->dev,channel,gain,target,readback):setInput(self->dev,channel,GAIN,gain,target,readback);
      memcpy((UInt8*)s+24,(UInt8*)readback+24,12);
      if(e==kIOReturnNotReady)e=0;
     }
    }
   }
   if(self->panelMode==2){
    int delta=(int8_t)b[20];
    BOOL trigger=!gesture&&pressed&&!self->wasPressed;
    if(trigger||(delta&&t-self->live.lastTurn>=0.12)){
     self->live.lastTurn=t;

     dispatch_async(dispatch_get_main_queue(),^{
      if(self->panel->online){
       const DawProfile *profile=profileForBundle(NSWorkspace.sharedWorkspace.frontmostApplication.bundleIdentifier);
       BOOL sent=sendLive(trigger?0:delta);
       BOOL focus=profile!=NULL;
       BOOL permission=CGPreflightPostEventAccess();
       self->livePermission.hidden=permission;
       NSLog(@"Forte DAW action=%d delivered=%d focus=%d permission=%d",trigger?0:delta,sent,focus,permission);
      }
     });
    }
   }
   self->wasPressed=pressed;
   touched=b[20]||((b[22]&0x1e)!=self->out.previous);
   int applied=0;
   if(!e){stage="dial";e=processDial(self->dev,&self->out,&self->dial,s,t,&applied);}
   touched=touched||applied;
   if(touched){
    NSLog(@"Forte hardware touch=%02x halfSteps=%d pair=%d raw=%d,%d,%d,%d result=%08x",b[22],applied,self->out.pair,self->out.raw[0],self->out.raw[1],self->out.raw[2],self->out.raw[3],e);
   }
   if(!e&&!self->drawing&&now-self->readTime>30&&t-self->lastPanelActivity>0.8){
    self->readTime=now;stage="periodic-read";e=readAll(self->dev,self->out.raw);
   }
  }
  if(!e){
   for(int i=0;i<2;i++)if(!muted(&self->out,i))self->out.savedMask&=~(1<<i);
   self->confirmed=self->out;
  }
  Outputs current=self->out;
  PanelMenu menu=self->hardwareMenu;
  int activeMode=self->panelMode;
  int activeInput=self->inputChannel;
  if(testing&&!e)displaySweep(s,elapsed);
  BOOL sent=NO,signal=NO;
  for(int i=0;i<10;i++)if(s[i]>=64)signal=YES;
  BOOL dim=!signal&&!touched&&now-active>90;
  BOOL menuUpdate=menu.open&&!testing&&self->valid;
  if(finish&&self->drawing){self->drawing=NO;self->valid=NO;}
  if(!e&&send&&!self->drawing&&(menuUpdate||NSProcessInfo.processInfo.systemUptime-self->lastPanelActivity>0.8)&&(finish||now-self->lastDraw>=(menuUpdate?0.35:1.0))){
   self->lastDraw=now;
   Frame f;render(f,s);
   if(testing){
    rect(f,0,116,160,12,0);
    label(f,65,118,"- TEST -",1,0xff40);
   }
   if(!testing)outputStrip(f,current);
   if(menu.open&&!testing){
    rect(f,0,114,160,14,0);
    label(f,48,117,menuTitle(menu.key,menu.choice),2,0xffff);
   }
   int b=dim?15:level;
   for(int i=0;i<N;i++){int v=f[i];f[i]=(((v>>11)*b/100)<<11)|((((v>>5)&63)*b/100)<<5)|((v&31)*b/100);}
   if(rotate)for(int i=0;i<N/2;i++){UInt16 t=f[i];f[i]=f[N-1-i];f[N-1-i]=t;}
   if(menuUpdate){
    // Keep the existing meter pixels while editing the bottom strip.
    int start=rotate?0:14*W;
    memcpy(f+start,self->last+start,(N-14*W)*sizeof(UInt16));
   }
   if(finish||!self->valid||memcmp(f,self->last,sizeof f)){
    memcpy(self->pendingFrame,f,sizeof f);
    self->cursor=0;self->drawing=YES;
   }
  }
  if(!e&&send&&self->drawing&&(menu.open||NSProcessInfo.processInfo.systemUptime-self->lastPanelActivity>0.8)){
   stage="oled";
   e=sendSlice(self->dev,self->pendingFrame,self->valid?self->last:NULL,&self->cursor);
   if(!e&&self->cursor==N){
    self->drawing=NO;sent=YES;
    memcpy(self->last,self->pendingFrame,sizeof(Frame));self->valid=YES;
   }
  }
  if(e&&self->dev){
   self->owned=NO;
   [self disconnectPanel];
  }
  NSData *data=[NSData dataWithBytes:s length:sizeof s];
  BOOL wake=signal||touched;
  dispatch_async(dispatch_get_main_queue(),^{
   self->busy=NO;if(wake)self->activity=now;
   self->refreshButton.enabled=YES;
   if(e&&send){
    self->enabled=NO;self->toggle.title=@"Start transfer";self->demo.enabled=NO;
   }
   if(e==kIOUSBTransactionTimeout||e==kIOReturnNotResponding||e==kIOReturnTimeout){
    [self pauseForTimeout];
   }
   if(e&&!self->pausedForFault){
    self->faults=MIN(self->faults+1,6);
    self->retry=NSDate.timeIntervalSinceReferenceDate+(e==kIOReturnNoDevice?2:MIN(60,10*self->faults));
   }else if(!e){
    self->faults=0;self->retry=0;
    self->refreshButton.title=@"Redraw";self->toggle.enabled=!self->restore;
   }
   BOOL smooth=!e&&!fresh&&!sent&&[self->panel animateLevel:current];
   BOOL redraw=!smooth&&(touched||sent||e||fresh||self->panel->online!=(!e)||
     self->panel->current.pair!=current.pair||memcmp(self->panel->current.raw,current.raw,sizeof current.raw));
   if(e||fresh){[self showDirect:D71Unknown connection:0];memset(self->knobQueue,0,sizeof self->knobQueue);}

   self->panel->online=!e; self->panel->current=current;
   if(e){self->refreshButton.title=@"Reconnect";self->toggle.enabled=NO;}
   if(!e&&self->probePending){
    self->probePending=NO;
    [self openMixer:nil];
   }
   if(e||fresh){self->mixValid=NO;self->blank81=0;}
   if(e||fresh){
    [self displayMix];
    if(!e&&self->reloadMix&&self->window.visible&&!self->switching)[self readMix:nil];
    else if(!e&&!self->switching)[self readMix:nil];
   }
   NSString *modeName=!e&&activeMode==2?@"DAW · Active":!e&&activeMode==1?[NSString stringWithFormat:@"Knob · Input %d gain",activeInput+1]:@"DAW";
   if(menu.open&&!e)modeName=[NSString stringWithFormat:@"Menu · %s",menuTitle(menu.key,menu.choice)];
   if(![modeName isEqualToString:self->panel->modeName])redraw=YES;
   self->panel->modeName=modeName;
   // Input flags (including phantom availability) can change independently of meters.
   if(memcmp((const UInt8*)self->inputState+23,(const UInt8*)data.bytes+23,13))redraw=YES;
   [self showInputs:data.bytes];
   if(redraw)[self updateMonitorButtons];
   NSString *newState=e?(e==kIOReturnNoDevice?@"Waiting for USB":(e==kIOReturnNotResponding||e==kIOUSBTransactionTimeout)?@"Retry pending":[NSString stringWithFormat:@"USB %08x",e]):testing?@"Silent display test":!send?@"Panel · OLED off":dim?@"OLED dimmed":@"Forte connected";
   if(self->pausedForFault){newState=self->faults>=3?@"Panel offline":@"Retry pending";self->toggle.enabled=NO;}
   if(![self->panel->state isEqualToString:newState])redraw=YES; self->panel->state=newState;
   if(sent)self->panel->frames++;
   if(testing&&sent)self->demoCount++;
   if(finish||e){
    if(self->restore)NSLog(@"Forte OLED test=%d liveRestored=%d status=%08x",self->demoCount,finish&&sent,e);
    self->restore=NO; self->demo.enabled=self->enabled; self->toggle.enabled=!e;
   }
   if(now-self->logTime>=0.055||redraw){
    UInt16 oldSamples[10];
    memcpy(oldSamples,self->panel->samples,sizeof oldSamples);
    memcpy(self->panel->samples,data.bytes,data.length);
    UInt16 previous[6];double clips[6];
    memcpy(clips,self->panel->clipUntil,sizeof clips);
    memcpy(previous,self->panel->held,sizeof previous);
    [self->panel updatePeaksAt:NSProcessInfo.processInfo.systemUptime reset:fresh||finish||e];
    [self moveMetersFrom:oldSamples reset:fresh||finish||e];
    if(!redraw && !NSApp.hidden)
     [self invalidateMetersFrom:oldSamples held:previous clips:clips];
    self->logTime=now;
   }
   if((sent&&self->panel->frames<=3)||e) NSLog(@"Forte stage=%s frames=%d status=%08x meters=%hu,%hu",stage,self->panel->frames,e,self->panel->samples[0],self->panel->samples[1]);
   if(redraw)[self->panel requestRedraw];
  });
 });
}
@end
int main(){
 @autoreleasepool{
 // One owner of the panel/OLED at a time: a second copy fighting over the
 // same control endpoint can wedge it. Hand off to the running copy.
 NSString *bundleID=NSBundle.mainBundle.bundleIdentifier;
 if(bundleID){
  for(NSRunningApplication *other in [NSRunningApplication runningApplicationsWithBundleIdentifier:bundleID]){
   if(other.processIdentifier!=NSProcessInfo.processInfo.processIdentifier){
    [other activateWithOptions:NSApplicationActivateIgnoringOtherApps];
    return 0;
   }
  }
 }
 NSApplication *app=NSApplication.sharedApplication;
 [app setActivationPolicy:NSApplicationActivationPolicyRegular];
 __attribute__((objc_precise_lifetime)) Controller *delegate=[Controller new];app.delegate=delegate;[app run];(void)delegate;
 }return 0;
}
