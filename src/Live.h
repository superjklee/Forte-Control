#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>

typedef struct {int rotation,press;double lastTurn;} LiveControls;
typedef struct {CGKeyCode plus,minus;CGEventFlags flags;} Turn;
typedef struct {
 NSString * __unsafe_unretained name;
 NSString * __unsafe_unretained bundle;
 Turn turns[4];
 CGKeyCode secondPress;
 CGEventFlags pressFlags;
} DawProfile;

#define CMD kCGEventFlagMaskCommand
#define SHIFT kCGEventFlagMaskShift
#define ALTCTRL (kCGEventFlagMaskAlternate|kCGEventFlagMaskControl)
#define SCROLL {0,0,0}
#define KEY(a,b,f) {kVK_##a,kVK_##b,f}
static const DawProfile profiles[]={
 {@"Ableton Live",@"com.ableton.live",{KEY(ANSI_KeypadPlus,ANSI_KeypadMinus,0),KEY(RightArrow,LeftArrow,0),KEY(UpArrow,DownArrow,0),SCROLL},kVK_Tab,0},
 {@"Cubase",@"com.steinberg.cubase",{KEY(ANSI_H,ANSI_G,0),SCROLL},kVK_ANSI_KeypadMultiply,0},
 {@"Reason",@"com.propellerheads.reason",{KEY(ANSI_H,ANSI_G,0),KEY(ANSI_Keypad8,ANSI_Keypad7,0),SCROLL},kVK_ANSI_KeypadMultiply,0},
 {@"Studio One",@"com.presonus.studioone",{KEY(ANSI_E,ANSI_W,0),KEY(ANSI_KeypadPlus,ANSI_KeypadMinus,0),KEY(ANSI_E,ANSI_W,SHIFT),SCROLL},kVK_ANSI_KeypadMultiply,0},
 {@"Pro Tools",@"com.avid.ProTools",{KEY(ANSI_RightBracket,ANSI_LeftBracket,CMD),KEY(ANSI_T,ANSI_R,0),KEY(ANSI_Keypad2,ANSI_Keypad1,0),SCROLL},0,0},
 {@"Logic Pro",@"com.apple.logic10",{KEY(RightArrow,LeftArrow,CMD),KEY(ANSI_Period,ANSI_Comma,0),KEY(DownArrow,UpArrow,CMD),SCROLL},kVK_ANSI_R,0},
 {@"Logic",@"com.apple.logic.pro",{KEY(RightArrow,LeftArrow,ALTCTRL),KEY(ANSI_Period,ANSI_Comma,0),KEY(DownArrow,UpArrow,ALTCTRL),SCROLL},kVK_ANSI_R,0},
 {@"GarageBand",@"com.apple.garageband10",{KEY(RightArrow,LeftArrow,ALTCTRL),KEY(RightArrow,LeftArrow,0),SCROLL},kVK_ANSI_R,0},
 {@"REAPER",@"com.cockos.reaper",{KEY(ANSI_Equal,ANSI_Minus,0),KEY(UpArrow,DownArrow,CMD|SHIFT),KEY(RightArrow,LeftArrow,CMD),SCROLL},kVK_ANSI_R,CMD},
 {@"iTunes",@"com.apple.iTunes",{KEY(UpArrow,DownArrow,CMD)},0,0}
};
#undef CMD
#undef SHIFT
#undef ALTCTRL
#undef SCROLL
#undef KEY

static const DawProfile *profileForBundle(NSString *bundle){
 for(int i=0;i<sizeof profiles/sizeof profiles[0];i++)
  if([bundle caseInsensitiveCompare:profiles[i].bundle]==NSOrderedSame&&bundle)return &profiles[i];
 return NULL;
}

static NSArray *rotationTitles(const DawProfile *profile);
static BOOL dawEvent(const DawProfile *profile,LiveControls controls,int delta,CGKeyCode *key,CGEventFlags *flags){
 if(!profile||controls.rotation<0||controls.rotation>3||controls.press<0||controls.press>1)return NO;
 if(!delta){
  if(controls.press&&!profile->secondPress)return NO;
  *key=controls.press?profile->secondPress:kVK_Space;
  *flags=controls.press?profile->pressFlags:0;
  return YES;
 }
 Turn turn=profile->turns[controls.rotation];
 if(controls.rotation>=rotationTitles(profile).count)return NO;
 *key=delta>0?turn.plus:turn.minus;
 *flags=turn.flags;
 return YES;
}

static NSArray *rotationTitles(const DawProfile *profile){
 int index=(int)(profile-profiles);
 if(index==0)return @[@"Zoom",@"Left / Right",@"Up / Down",@"Scroll"];
 if(index==1)return @[@"Zoom",@"Scroll"];
 if(index==2||index==7)return @[@"Zoom",@"Seek",@"Scroll"];
 if(index==4)return @[@"Zoom",@"A–Z zoom",@"Seek",@"Scroll"];
 if(index==8)return @[@"Zoom",@"Vertical zoom",@"Seek",@"Scroll"];
 if(index==9)return @[@"Volume"];
 return @[@"Zoom",@"Seek",@"Vertical zoom",@"Scroll"];
}
static LiveControls dawSettings(const DawProfile *profile){
 NSUserDefaults *defaults=NSUserDefaults.standardUserDefaults;
 NSInteger rotation=[defaults integerForKey:[profile->bundle stringByAppendingString:@".rotation"]];
 NSInteger press=[defaults integerForKey:[profile->bundle stringByAppendingString:@".press"]];
 if(rotation<0||rotation>=rotationTitles(profile).count)rotation=0;
 if(press!=1||!profile->secondPress)press=0;
 return (LiveControls){(int)rotation,(int)press,0};
}
static BOOL sendLive(int delta){
 NSRunningApplication *app=NSWorkspace.sharedWorkspace.frontmostApplication;
 const DawProfile *profile=profileForBundle(app.bundleIdentifier);
 CGKeyCode key;CGEventFlags flags;
 if(!profile||!dawEvent(profile,dawSettings(profile),delta,&key,&flags)||!CGPreflightPostEventAccess())return NO;
 if(delta&&!key){
  CGEventRef scroll=CGEventCreateScrollWheelEvent(NULL,kCGScrollEventUnitLine,1,delta>0?1:-1);
  if(!scroll)return NO;
  CGEventPostToPid(app.processIdentifier,scroll);CFRelease(scroll);
  return YES;
 }
 CGEventRef down=CGEventCreateKeyboardEvent(NULL,key,true);
 CGEventRef up=CGEventCreateKeyboardEvent(NULL,key,false);
 if(down&&up){
  CGEventSetFlags(down,flags);CGEventSetFlags(up,flags);
  CGEventPostToPid(app.processIdentifier,down);CGEventPostToPid(app.processIdentifier,up);
 }
 BOOL success=down&&up;
 if(down)CFRelease(down);
 if(up)CFRelease(up);
 return success;
}
