#pragma once
#include <math.h>
#include <string.h>
#include <stdbool.h>
#include "Loudness.h"
#include "Correlation.h"
#include "Spectrum.h"
typedef enum { Tuner, Loudness, Correlation, Spectrum, ModuleCount } AnalysisMode;
typedef struct { AnalysisMode mode; int source,reference; bool fine,macEnabled; } AnalysisOptions;
typedef struct {
 double hz,cents,level,opacity;
 int note;
 LoudReading loud;
 StereoReading stereo;
 SpectrumReading spectrum;
 bool valid;
} AnalysisReading;

typedef struct {
 float history[2048];
 unsigned pos,fill,phase,miss;
 double partial;
} PitchTracker;
typedef struct {
 AnalysisOptions options;
 AnalysisReading result;
 double rate;
 PitchTracker pitch;
 LoudMeter meter;
 StereoMeter stereo;
 SpectrumMeter spectrum;
} Processor;

static void resetProcessor(Processor *p,AnalysisOptions options,double rate){
 memset(p,0,sizeof *p);
 p->options=options;p->rate=rate;
 p->result.level=-120;
 if(options.mode==Spectrum)initSpectrum(&p->spectrum,&p->result.spectrum,options.fine);
 p->stereo.step=lround(rate/20);
 if(options.mode==Loudness&&rate>0)initLoud(&p->meter,rate);
}
static int pitchStride(double rate){return fmax(1,round(rate/16000));}
static void feedProcessor(Processor *p,const float *samples,unsigned frames){
 if(p->options.mode==Loudness){feedLoud(&p->meter,samples,frames,p->options.source);return;}
 if(p->options.mode==Correlation){feedStereo(&p->stereo,samples,frames);return;}
 if(p->options.mode==Spectrum){feedSpectrum(&p->spectrum,samples,frames);return;}
 PitchTracker *t=&p->pitch;
 int stride=pitchStride(p->rate);
 for(unsigned i=0;i<frames;i++){
  t->partial+=samples[2*i+(p->options.source==1)];
  if(++t->phase==stride){
   t->history[t->pos++%2048]=t->partial/stride;
   t->partial=0;t->phase=0;
   if(t->fill<2048)t->fill++;
  }
 }
}
// YIN difference and cumulative mean, with interpolation on the raw minimum.
static double detectPitch(PitchTracker *t,double fs,double *level){
 float x[1536];
 if(t->fill<1536)return 0;
 double power=0;
 for(int i=0;i<1536;i++){
  x[i]=t->history[(t->pos-1536+i)%2048];
  if(i>=1024)power+=x[i]*x[i];
 }
 *level=10*log10(fmax(power/512,1e-12));
 if(*level < -65)return 0;
 double d[768]={0},sum=0;
 int limit=fmin(766,ceil(fs/27));
 for(int lag=1;lag<=limit+1;lag++){
  float energy=0;
  for(int j=0;j<768;j++){
   float v=x[j]-x[j+lag];energy+=v*v;
  }
  d[lag]=energy;sum+=energy;
  int k=lag-1;
  if(k<fs/1600 || sum<=energy || d[k]*k>.12*(sum-energy))continue;
  if(d[k]>=d[k-1]||d[k]>energy)continue;
  double delta=.5*(d[k-1]-energy)/(d[k-1]+energy-2*d[k]);
  return fs/(k+delta);
 }
 return 0;
}
static AnalysisReading readProcessor(Processor *p){
 AnalysisReading *r=&p->result;
 r->valid=true;
 if(p->options.mode==Loudness){r->loud=readLoud(&p->meter);return *r;}
 if(p->options.mode==Correlation){r->stereo=readStereo(&p->stereo);return *r;}
 if(p->options.mode==Spectrum){readSpectrum(&p->spectrum,&r->spectrum,p->rate,p->options.source);return *r;}
 double hz=detectPitch(&p->pitch,p->rate/pitchStride(p->rate),&r->level);
 if(hz>0){
  double note=69+12*log2(hz/p->options.reference);
  r->hz=hz;r->note=lround(note);r->cents=100*(note-r->note);
  p->pitch.miss=0;r->opacity=1;
 }else{
  r->opacity=r->hz?fmin(1,fmax(0,(12.-++p->pitch.miss)/6)):0;
  if(!r->opacity)r->hz=0;
 }
 return *r;
}
