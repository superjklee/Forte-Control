#pragma once
// The right edge is fixed per field. Each field keeps the same precision.
static NSDictionary *numberStyle(double size,int color,int weight){
 NSFont *font=[NSFont monospacedDigitSystemFontOfSize:size weight:weight>=600?NSFontWeightSemibold:NSFontWeightMedium];
 return @{NSFontAttributeName:font,NSForegroundColorAttributeName:rgb(color),NSKernAttributeName:@0};
}
static NSPoint numberOrigin(NSString *s,NSDictionary *style,double right,double y){
 NSSize extent=[s sizeWithAttributes:style];
 return NSMakePoint(right-extent.width,y-extent.height/2);
}
static void analysisNumber(NSString *s,double right,double y,double size,int color,int weight){
 NSDictionary *style=numberStyle(size,color,weight);
 [s drawAtPoint:numberOrigin(s,style,right,y) withAttributes:style];
}
