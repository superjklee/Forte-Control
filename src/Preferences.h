// Controller methods. Preferences owns its controls independently of the mixer.
-(void)applyAppearance:(id)sender {
 NSInteger choice=theme.selectedSegment;
 if(sender)[NSUserDefaults.standardUserDefaults setObject:choice?@"dark":@"light" forKey:@"ForteAppearance"];
 NSAppearance *a=[NSAppearance appearanceNamed:choice?NSAppearanceNameDarkAqua:NSAppearanceNameAqua];
 window.appearance=a;preferences.appearance=a;
 panel.needsDisplay=YES;
}
-(void)applyWindowLevel:(NSButton*)sender {
 BOOL floating=sender.state==NSControlStateValueOn;
 window.level=floating?NSFloatingWindowLevel:NSNormalWindowLevel;
 preferences.level=window.level;
 if(sender.window)[NSUserDefaults.standardUserDefaults setBool:!floating forKey:@"DisableAlwaysOnTop"];
}
-(void)installPreferences {
 preferences=[[NSWindow alloc]initWithContentRect:NSMakeRect(0,0,514,614)
  styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable backing:NSBackingStoreBuffered defer:NO];
 preferences.releasedWhenClosed=NO;preferences.title=@"Preferences";
 preferences.contentView=[[PreferencesCanvas alloc] initWithFrame:preferences.contentView.bounds];
 NSView *root=preferences.contentView;
 void (^place)(NSView*,int,int,int,int)=^(NSView *v,int x,int y,int w,int h){
  [root addSubview:v];v.frame=NSMakeRect(x,614-y-h,w,h);v.hidden=NO;
 };
 void (^label)(NSString*,int,int,int,BOOL)=^(NSString *s,int x,int y,int w,BOOL strong){
  NSTextField *field=[NSTextField labelWithString:s];
  field.font=[NSFont systemFontOfSize:13 weight:strong?NSFontWeightSemibold:NSFontWeightRegular];
  place(field,x,y,w,19);
 };
 for(NSNumber *y in @[@66,@125,@227,@322,@459]){
  NSBox *line=[NSBox new];line.boxType=NSBoxSeparator;place(line,22,y.intValue,470,1);
 }
 label(@"Appearance",24,25,135,YES);
 theme=[NSSegmentedControl segmentedControlWithLabels:@[@"Light",@"Dark"] trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(applyAppearance:)];
 theme.selectedSegment=[[NSUserDefaults.standardUserDefaults stringForKey:@"ForteAppearance"] isEqual:@"light"]?0:1;
 place(theme,167,18,324,30);
 label(@"Meter hold",24,88,125,YES);label(@"Peak",169,88,44,NO);place(peakPopup,214,80,96,30);
 label(@"Clip",352,88,38,NO);place(clipPopup,394,80,97,30);
 label(@"Sample rate",24,147,136,YES);place(ratePopup,166,139,158,30);
 place(restoreRate,330,142,166,25);place(clockStatus,168,175,327,42);
 clockStatus.maximumNumberOfLines=2;clockStatus.lineBreakMode=NSLineBreakByWordWrapping;
 label(@"Presets",24,251,117,YES);
 for(int i=0;i<3;i++)place(presetButtons[i],163+111*i,240,107,34);
 presetNote=[NSTextField labelWithString:@""];presetNote.font=[NSFont systemFontOfSize:11];
 presetNote.textColor=NSColor.secondaryLabelColor;place(presetNote,24,282,466,32);
 presetNote.maximumNumberOfLines=2;presetNote.lineBreakMode=NSLineBreakByWordWrapping;
 label(@"DAW control",24,345,135,YES);place(dawChoice,165,336,199,30);place(livePermission,370,335,122,34);
 label(@"Turn knob",24,386,130,NO);place(rotation,165,377,326,30);
 label(@"Press knob",24,426,130,NO);place(press,165,417,326,30);
 label(@"OLED brightness",24,482,142,YES);place(light,167,477,180,26);place(flip,358,478,136,26);
 place(refreshButton,20,515,121,34);place(toggle,146,515,152,34);place(demo,303,515,190,34);
 deviceNote=[NSTextField labelWithString:@""];deviceNote.font=[NSFont systemFontOfSize:12];
 place(deviceNote,24,550,464,25);
 NSButton *pin=[NSButton checkboxWithTitle:@"Always on Top" target:self action:@selector(applyWindowLevel:)];
 pin.state=![NSUserDefaults.standardUserDefaults boolForKey:@"DisableAlwaysOnTop"];
 [self applyWindowLevel:pin];
 place(pin,22,576,195,22);
 NSBundle *bundle=NSBundle.mainBundle;
 NSString *version=[bundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"];
 NSString *build=[bundle objectForInfoDictionaryKey:@"CFBundleVersion"];
 if(version.length && build.length){
  NSTextField *footer=[NSTextField labelWithString:[NSString stringWithFormat:@"Version %@ (%@)",version,build]];
  footer.font=[NSFont systemFontOfSize:11];
  footer.textColor=NSColor.secondaryLabelColor;
  footer.alignment=NSTextAlignmentRight;
  place(footer,224,579,268,16);
 }
 [self applyAppearance:nil];[preferences center];
 NSMenu *menu=[NSMenu new];NSMenuItem *rootItem=[NSMenuItem new];[menu addItem:rootItem];
 NSMenu *appMenu=[NSMenu new];rootItem.submenu=appMenu;
 [appMenu addItemWithTitle:@"Preferences…" action:@selector(showPrefsPage:) keyEquivalent:@","].target=self;
 [appMenu addItem:NSMenuItem.separatorItem];
 [appMenu addItemWithTitle:@"Hide Forte Control" action:@selector(hide:) keyEquivalent:@"h"].target=NSApp;
 [appMenu addItem:NSMenuItem.separatorItem];
 [appMenu addItemWithTitle:@"Quit Forte Control" action:@selector(terminate:) keyEquivalent:@"q"];
 NSMenuItem *deviceItem=[NSMenuItem new];[menu addItem:deviceItem];
 NSMenu *deviceMenu=[[NSMenu alloc]initWithTitle:@"Device"];deviceItem.submenu=deviceMenu;
 [deviceMenu addItemWithTitle:@"Switch output" action:@selector(switchOutput:) keyEquivalent:@""].target=self;
 [deviceMenu addItemWithTitle:@"Read mixer from device" action:@selector(openMixer:) keyEquivalent:@"r"].target=self;
 [deviceMenu addItemWithTitle:@"Close window" action:@selector(performClose:) keyEquivalent:@"w"];
 NSApp.mainMenu=menu;
}
-(void)showPrefsPage:(id)sender {
 [self refreshRatePopup];livePermission.hidden=CGPreflightPostEventAccess();
 [preferences makeKeyAndOrderFront:nil];[self refreshStyles];
}
