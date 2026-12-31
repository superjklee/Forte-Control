#include <stdlib.h>
#include "AnalyzerDSP.h"
#include <assert.h>
#include <stdio.h>
static Processor p;
static float block[4096*2];
static void testPitch(void){
 double worst=0;
 double tones[]={30.868,41.203,55,82.407,110,146.83,196,246.94,329.628,440,660,880,1046.5};
 for(int rate=44100;rate<=96000;rate=rate==44100?48000:rate*2)
 for(int ch=0;ch<2;ch++)
 for(int i=0;i<sizeof tones/sizeof *tones;i++){
  resetProcessor(&p,(AnalysisOptions){Tuner,ch,440},rate);
  double f=tones[i];
  for(int n=0;n<100;n++){
   for(int j=0;j<256;j++){
    double phase=2*M_PI*f*(n*256+j)/rate;
    block[2*j+ch]=.25*sin(phase)+.06*sin(phase*2);
    block[2*j+1-ch]=.7*sin(phase*1.5);
   }
   feedProcessor(&p,block,256);
   if(n>=50 && n%8==0){
    AnalysisReading r=readProcessor(&p);
    double error=fabs(1200*log2(r.hz/f));
    if(!(error<=2)){fprintf(stderr,"%d Hz tone %.3f detected %.3f error %.3f cents\n",rate,f,r.hz,error);abort();}
    worst=fmax(worst,error);
    if(f==440)assert(r.note==69 && fabs(r.cents)<2);
   }
  }
 }
 memset(block,0,sizeof block);
 for(int i=0;i<4;i++)feedProcessor(&p,block,4096);
 assert(readProcessor(&p).opacity==1);
 for(int i=0;i<8;i++)readProcessor(&p);
 assert(p.result.opacity>0&&p.result.opacity<1);
 for(int i=0;i<5;i++)assert(i<4||!p.result.hz), (void)readProcessor(&p);
 printf("PASS tuning 44.1/48/96 kHz both inputs, hold/fade, worst %.3f cents\n",worst);
}
static void testLoud(void){
 for(int rate=44100;rate<=96000;rate=rate==44100?48000:rate*2)
 for(int src=0;src<3;src++){
  resetProcessor(&p,(AnalysisOptions){Loudness,src,440},rate);
  for(int n=0;n<30;n++){
   for(int j=0;j<rate/100;j++)block[2*j]=block[2*j+1]=.1*sin(2*M_PI*1000*j/rate);
   for(int i=0;i<10;i++)feedProcessor(&p,block,rate/100);
   LoudReading v=readProcessor(&p).loud;
   assert(isfinite(v.momentary)==(n>=3)&&isfinite(v.shortTerm)==(n>=29));
   if(n==29){
    assert(fabs(v.momentary+(src==2?20:23.01))<.12);
    assert(fabs(v.shortTerm-v.momentary)<.01&&fabs(v.rms+23.01)<.01);
    assert(fabs(v.held+20)<.1&&!v.clips);
   }
  }
  for(int j=0;j<4096;j++)block[2*j]=block[2*j+1]=1.05*sin(M_PI*j/2+M_PI/4);
  feedProcessor(&p,block,4096);
  LoudReading v=readProcessor(&p).loud;
  assert(v.clips>0&&v.held>0&&v.held<1&&v.lastClip>=3);
  memset(block,0,sizeof block);
  for(int j=0;j<12;j++)feedProcessor(&p,block,4096);
  v=readProcessor(&p).loud;
  assert(!isfinite(v.momentary)&&isfinite(v.shortTerm)&&v.held>0);
 }
 puts("PASS LUFS 400ms/3s, RMS, 4x intersample overload, hold and clip log");
}
static void testStereo(void){
 resetProcessor(&p,(AnalysisOptions){Correlation,2,440},48000);
 for(int mode=0;mode<5;mode++){
  for(int i=0;i<2400;i++){
   double t=M_PI*i/24;
   block[2*i]=mode==4?0:.5*sin(t);
   block[2*i+1]=mode==0?.5*sin(t):mode==1?-.5*sin(t):mode==2?.5*cos(t):0;
  }
  for(int i=0;i<8;i++)feedProcessor(&p,block,2400);
  StereoReading v=readProcessor(&p).stereo;
  assert(v.valid==(mode<3));
  if(mode<3)assert(fabs(v.phase-(mode==0?1:mode==1?-1:0))<1e-6);
  if(mode==0)assert(!isfinite(v.side)&&fabs(v.mid+9.03)<.01);
  if(mode==1)assert(!isfinite(v.mid)&&fabs(v.side+9.03)<.01);
 }
 puts("PASS stereo +1/-1/0, mid/side, single-channel dropout and silence");
}
static void testSpectrum(void){
 for(int fine=0;fine<2;fine++)for(int src=0;src<3;src++){
  int n=fine?4096:2048;
  resetProcessor(&p,(AnalysisOptions){Spectrum,src,440,fine},48000);
  for(int j=0;j<n;j++){
   block[2*j]=.5*sin(2*M_PI*937.5*j/48000);block[2*j+1]=-block[2*j];
  }
  feedProcessor(&p,block,n-1);assert(!readProcessor(&p).spectrum.ready);
  feedProcessor(&p,block+2*(n-1),1);
  SpectrumReading v=readProcessor(&p).spectrum;
  assert(v.ready && v.frequency==937.5 && fabs(v.peak+6.0206)<.02);
  int band=floor(Bands*log10(937.5/20)/3);
  assert(fabs(v.trace[0].db[band]-v.peak)<.001);
  memset(block,0,sizeof block);feedProcessor(&p,block,n);v=readProcessor(&p).spectrum;
  assert(!v.frequency&&v.trace[0].db[band]==-96&&fabs(v.trace[0].hold[band]+6.4206)<.02);
 }
 puts("PASS vDSP 2048/4096 937.5 Hz -6.02 dBFS, inverted stereo, decay");
}
static void testTilt(void){
 const double slopes[]={0,3,4.5,6};
 assert(slopeDB[DefaultTilt]==4.5);
 for(int fine=0;fine<=1;fine++)for(int octave=-1;octave<=2;octave++){
  int n=fine?4096:2048;
  double f=ldexp(1000.,octave);
  // At 32 kHz these tones fall exactly on FFT bins in both sizes.
  resetProcessor(&p,(AnalysisOptions){Spectrum,0,440,fine},32000);
  for(int i=0;i<n;i++)block[2*i]=.1*sin(2*M_PI*f*i/32000);
  feedProcessor(&p,block,n);
  SpectrumReading v=readProcessor(&p).spectrum;
  int b=floor(Bands*log10(f/20)/3);
  assert(v.frequency==f&&fabs(v.peak+20)<.001);
  for(int t=0;t<TiltCount;t++){
   double expected=-20+slopes[t]*octave;
   assert(fabs(v.trace[t].db[b]-expected)<.001);
   assert(fabs(v.trace[t].hold[b]-expected)<.001);
  }
  memset(block,0,sizeof block);feedProcessor(&p,block,n);
  v=readProcessor(&p).spectrum;
  for(int t=0;t<TiltCount;t++){
   assert(fabs(v.trace[t].hold[b]-(-20.4+slopes[t]*octave))<.001);
   for(int i=0;i<Bands;i++)assert(v.trace[t].db[i]==-96);
  }
 }
 puts("PASS tilt 0/3/4.5/6 dB/oct, 500/1000/2000/4000 Hz, raw dBFS, hold and silence");
}
int main(void){testPitch();testLoud();testStereo();testSpectrum();testTilt();}
