#pragma once
#include <math.h>

// Positions in the console bar's visible dB range. Never feed these back to peaks.
typedef struct { double from,to,start,duration; } MeterMotion;
static double meterPosition(double level){return fmin(0.,fmax(-60.,level));}
static double meterAt(const MeterMotion *m,double now){
 if(m->duration<=0 || now>=m->start+m->duration)return m->to;
 double t=fmax(0.,(now-m->start)/m->duration);
 return m->from+(m->to-m->from)*t*(2.-t);
}
static MeterMotion meterTransition(double from,double to,double now){
 from=meterPosition(from);to=meterPosition(to);
 // Show rises in the measurement frame, glide down before the next packet.
 return (MeterMotion){fmax(from,to),to,now,from>to?.125:0.};
}
