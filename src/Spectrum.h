#pragma once
#include <Accelerate/Accelerate.h>
#include <pthread.h>
enum { Bands=96, TiltCount=4, DefaultTilt=2 };
static const double slopeDB[TiltCount]={0,3,4.5,6};
typedef struct {float db[Bands],hold[Bands];} SpectrumTrace;
typedef struct {SpectrumTrace trace[TiltCount];double frequency,peak;bool ready;} SpectrumReading;
typedef struct {
 float x[2][4096],window[4096],real[4096],imag[4096],power[2048];
 unsigned pos,filled,size;
} SpectrumMeter;
static FFTSetup spectrumPlan;
static pthread_once_t planOnce=PTHREAD_ONCE_INIT;
static void preparePlan(void){spectrumPlan=vDSP_create_fftsetup(12,kFFTRadix2);}
static void initSpectrum(SpectrumMeter *m,SpectrumReading *r,bool fine){
 pthread_once(&planOnce,preparePlan);
 m->size=fine?4096:2048;
 vDSP_hann_window(m->window,m->size,vDSP_HANN_DENORM);
 for(int t=0;t<TiltCount;t++)for(int i=0;i<Bands;i++)r->trace[t].hold[i]=-96;
}
static void feedSpectrum(SpectrumMeter *m,const float *data,unsigned count){
 for(unsigned i=0;i<count;i++){
  m->x[0][m->pos]=data[2*i];m->x[1][m->pos]=data[2*i+1];
  m->pos=(m->pos+1)%m->size;
  if(m->filled<m->size)m->filled++;
 }
}
static void readSpectrum(SpectrumMeter *m,SpectrumReading *r,double rate,int source){
 unsigned n=m->size;
 if(m->filled<n||!spectrumPlan)return;
 int channels=source>=2?2:1;
 memset(m->power,0,sizeof m->power);
 for(int c=0;c<channels;c++){
  float *x=m->x[channels==1?source:c];
  for(int j=0;j<n;j++)m->real[j]=x[(m->pos+j)%n]*m->window[j];
  memset(m->imag,0,n*sizeof(float));
  DSPSplitComplex z={m->real,m->imag};
  vDSP_fft_zip(spectrumPlan,&z,1,n==4096?12:11,FFT_FORWARD);
  for(int k=1;k<n/2;k++)m->power[k]+=m->real[k]*m->real[k]+m->imag[k]*m->imag[k];
 }
 r->ready=true;r->frequency=0;r->peak=-96;
 for(int t=0;t<TiltCount;t++)for(int i=0;i<Bands;i++)r->trace[t].db[i]=-96;
 for(int k=1;k<n/2;k++){
  double f=k*rate/n;
  if(f<20||f>20000)continue;
  int band=fmin(Bands-1,floor(Bands*log10(f/20)/3));
  double db=powerDB(m->power[k]*16./(n*n*channels));
  if(db>r->peak){r->peak=db;r->frequency=f;}
  // Apply the slope at the actual bin frequency before grouping. Keep peak dBFS raw.
  double octaves=log2(f/1000.);
  for(int t=0;t<TiltCount;t++){
   float *value=&r->trace[t].db[band];
   *value=fmax(*value,db+slopeDB[t]*octaves);
  }
 }
 for(int t=0;t<TiltCount;t++){
  SpectrumTrace *line=&r->trace[t];
  for(int i=0;i<Bands;i++)line->hold[i]=fmax(line->db[i],line->hold[i]-.4);
 }
}
