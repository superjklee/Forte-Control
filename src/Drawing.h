#import <CoreText/CoreText.h>
static NSURL *artURL(NSString *file){
 NSURL *url=[NSBundle.mainBundle.resourceURL URLByAppendingPathComponent:file];
#ifdef FORTE_TEST
 url=[NSURL fileURLWithPath:file];
#endif
 return url;
}
static NSFont *inter(double size,int weight){
 static NSMutableDictionary *fonts;
 static CGFontRef face;
 if(!fonts){
  fonts=[NSMutableDictionary dictionary];
  CGDataProviderRef provider=CGDataProviderCreateWithURL((__bridge CFURLRef)artURL(@"Inter.ttf"));
  if(provider){face=CGFontCreateWithDataProvider(provider);CGDataProviderRelease(provider);}
 }
 if(!face)return [NSFont systemFontOfSize:size weight:NSFontWeightMedium];
 NSNumber *key=@(weight*1000+round(size*10));
 if(!fonts[key]){
  NSDictionary *attrs=@{(__bridge NSString*)kCTFontVariationAttribute:@{@2003265652:@(weight)}};
  CTFontDescriptorRef d=CTFontDescriptorCreateWithAttributes((__bridge CFDictionaryRef)attrs);
  fonts[key]=CFBridgingRelease(CTFontCreateWithGraphicsFont(face,size,NULL,d));
  CFRelease(d);
 }
 return fonts[key];
}
static void type(NSString *s,double x,double y,double z,int c,int weight,double limit){
 if(!s.length)return;
 NSDictionary *a=@{NSFontAttributeName:weight==0?[NSFont monospacedSystemFontOfSize:z weight:NSFontWeightMedium]:inter(z,weight),NSForegroundColorAttributeName:rgb(c)};
 NSSize size=[s sizeWithAttributes:a];
 [NSGraphicsContext saveGraphicsState];
 NSAffineTransform *t=[NSAffineTransform transform];[t translateXBy:x yBy:y];
 if(size.width>limit)[t scaleXBy:limit/size.width yBy:1];
 [t concat];[s drawAtPoint:NSMakePoint(-size.width/2,-size.height/2) withAttributes:a];
 [NSGraphicsContext restoreGraphicsState];
}
// Weight 0 selects the fixed-pitch face only for live meter readings.
static void meterNumber(NSString *s,double x,double y,double z,int color,double limit){
 type(s,x,y,z,color,0,limit);
}
static void textAt(NSString *s,double x,double y,double size,int c){type(s,x,y,size,c,500,500);}
static void dot(double x,double y,double r,int c){
 [rgb(c) setFill];[[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x-r,y-r,2*r,2*r)] fill];
}
static void line(double x,double y,double a,double b,int c,double w){
 NSBezierPath *p=[NSBezierPath bezierPath];p.lineWidth=w;p.lineCapStyle=NSLineCapStyleRound;
 [p moveToPoint:NSMakePoint(x,y)];[p lineToPoint:NSMakePoint(a,b)];[rgb(c) setStroke];[p stroke];
}
static void symbol(NSString *name,double x,double y,double size,int c){
 // Main-thread drawing uses a fixed set of names, point sizes and palette colors.
 static NSMutableDictionary<NSArray *,NSImage *> *symbols;
 if(!symbols)symbols=[NSMutableDictionary dictionary];
 NSArray *key=@[name,@(size),@(c)];
 NSImage *s=symbols[key];
 if(!s){
  NSImage *source=[NSImage imageWithSystemSymbolName:name accessibilityDescription:nil];
  s=[source imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:size weight:NSFontWeightMedium]];
  s=[s imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPaletteColors:@[rgb(c)]]];
  if(!s)return;
  symbols[key]=s;
 }
 [s drawInRect:NSMakeRect(x-s.size.width/2,y-s.size.height/2,s.size.width,s.size.height) fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1 respectFlipped:YES hints:nil];
}
static void wordmark(BOOL dark){
 static NSImage *marks[2];
 if(!marks[dark]){
  NSImage *mask=[[NSImage alloc]initWithContentsOfURL:artURL(@"Wordmark.png")];
  if(!mask)return;
  [mask lockFocus];[rgb(dark?0xdadfe2:0x202427) setFill];
  NSRectFillUsingOperation(NSMakeRect(0,0,mask.size.width,mask.size.height),NSCompositingOperationSourceAtop);
  [mask unlockFocus];marks[dark]=mask;
 }
 double h=52.*92/246;
 [marks[dark] drawInRect:NSMakeRect(363.5-26,388.5-h/2,52,h) fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1 respectFlipped:YES hints:nil];
}
static void bar(int x,int y,int w,int h,double v,double held,BOOL clip,int lit){
 box(NSMakeRect(x,y,w,h),0x303739,1);
 // Only the twelve fixed meter rectangles define geometry. Levels and colors stay live.
 static NSMutableDictionary<NSValue *,NSArray<NSBezierPath *> *> *meters;
 if(!meters)meters=[NSMutableDictionary dictionary];
 NSValue *key=[NSValue valueWithRect:NSMakeRect(x,y,w,h)];
 NSArray<NSBezierPath *> *segments=meters[key];
 if(!segments){
  NSMutableArray *pathsForMeter=[NSMutableArray arrayWithCapacity:h/3];
  for(int i=0;i<h/3;i++){
   NSRect segment=NSMakeRect(x,y+h-3*i-2.35,w,2.35);
   [pathsForMeter addObject:[NSBezierPath bezierPathWithRoundedRect:segment xRadius:0 yRadius:0]];
  }
  meters[key]=segments=pathsForMeter;
 }
 for(int i=0;i<h/3;i++){
  double level=-60+180.*i/h;
  if(level<v||(held>level&&held<=level+180./h)){
   [rgb(level>-12?0xe8b85d:lit) setFill];
   [segments[i] fill];
  }
 }
 if(clip)box(NSMakeRect(x,y,w,4),0xf4554d,0);
}
static void dialAt(int x,int y,int r,double fraction,int lit,int ink,BOOL dark){
 dot(x,y,r+4,0x111417);
 double end=-135+270*MIN(1,MAX(0,fraction));
 NSBezierPath *arc=[NSBezierPath bezierPath];arc.lineWidth=2;arc.lineCapStyle=NSLineCapStyleRound;
 for(int j=0;j<2;j++){
  [arc removeAllPoints];
  double a=j?end:135;
  [arc appendBezierPathWithArcWithCenter:NSMakePoint(x,y) radius:r+2 startAngle:-225 endAngle:a-90 clockwise:NO];
  [rgb(j?lit:0x50585e) setStroke];if(a> -135)[arc stroke];
 }
 dot(x,y,r,dark?0x41484e:0xaebbbd);
 double dx=sin(end*M_PI/180)*r,dy=-cos(end*M_PI/180)*r;
 line(x+dx*.56,y+dy*.56,x+dx*.91,y+dy*.91,ink,2);
}
static void lamp(int x,int y,BOOL active,BOOL available,BOOL dark,int accent){
 dot(x,y,6.7,active?accent:available?(dark?0x828b91:0xb4bcbc):(dark?0x53585a:0xc7cccd));
 dot(x,y,5.6,active?accent:!available?(dark?0x373c40:0xd7dbdc):dark?0x23282d:0xf9faf9);
}
static NSString *levelText(double v){
 return v<=-96?@"−∞":[NSString stringWithFormat:@"%.1f",v];
}
