#pragma once
#include "direct71.h"
static Matrix mix72Signal(const MixState *mix,int mode){
 Matrix m=audibleMix(mix);
 for(int i=0;i<2;i++)if(!(mode&(1<<i)))
  for(int b=0;b<4;b++)m.gain[i+4][b]=INT16_MIN;
 return m;
}
static int mix72Mode(const Matrix *m){
 int mode=0,stereo=1;
 for(int i=0;i<2;i++)for(int b=0;b<4;b++)if(m->gain[i+4][b]!=INT16_MIN){
  mode|=1<<i;if(b%2!=i)stereo=0;
 }
 return mode&&stereo?mode|4:mode;
}
// ForteDaemon 1.2 PAN_LAW (docs/17i-pan.md), expressed as positive dB loss.
// Both sides get the same smooth center correction, so L-R is unchanged.
static inline int inputPanCut(double toward){
 double loss=(134./360.)*(pow(19.,1.-toward)-1.);
 if(fabs(toward)<.25)
  loss-=(6.7-1542./256.)*.5*(1.+cos(4.*M_PI*toward));
 return (int)lrint(loss*256.);
}
static inline void inputPanGains(int16_t *g,int level,double pan){
 for(int side=0;side<2;side++){
  int cut=inputPanCut(side?pan:-pan);
  g[side]=(int16_t)fmax(INT16_MIN,fmin(0,level)-cut);
 }
}
static inline int inputFader(const int16_t *g,double *pan){
 int peak=g[0]>g[1]?g[0]:g[1];
 if(peak==INT16_MIN){*pan=0;return INT16_MIN;}
 if(g[0]==INT16_MIN||g[1]==INT16_MIN){
  // One side below the device floor cannot identify a unique pan.
  *pan=g[0]==INT16_MIN?1:-1;
  return peak;
 }
 // Difference in dB = 2 * (134/360) * 19 * sinh(pan * log(19)).
 double delta=(g[1]-g[0])/256.;
 *pan=asinh(delta*360./(2.*134.*19.))/log(19.);
 return (int)fmin(0,peak+inputPanCut(fabs(*pan)));
}
static void mix72Link(MixState *mix,int prior,int next){
 if(!((prior^next)&D71Link))return;
 for(int i=0;i<2;i++)for(int p=0;p<2;p++){
  int16_t *g=mix->base.gain[i+4]+2*p;
  double pan;
  int level=inputFader(g,&pan);
  inputPanGains(g,level,(next&D71Link)?(i?1:-1):0);
 }
}
static int mix72HasDAW(const Matrix *m){
 for(int i=0;i<4;i++)for(int b=0;b<4;b++)if(m->gain[i][b]!=INT16_MIN)return 1;
 return 0;
}
static int mix72Valid(const Matrix *m){
 for(int i=0;i<6;i++)if(m->route[i]!=i)return 0;
 return validRoutes(m);
}
