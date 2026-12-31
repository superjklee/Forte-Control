#pragma once
#include <math.h>
#include <stdbool.h>
// BS.1770 K-weighting and a four-phase windowed-sinc peak estimator.
typedef struct {double b0,b1,b2,a1,a2,z1,z2;} Biquad;
static double tickFilter(Biquad *b,double x){
 double y=b->b0*x+b->z1;
 b->z1=b->b1*x-b->a1*y+b->z2;b->z2=b->b2*x-b->a2*y;
 return y;
}
typedef struct {
 double momentary,shortTerm,rms,peak,held,lastClip;
 unsigned clips;
} LoudReading;
typedef struct {
 Biquad shelf[2],high[2];
 double kernel[3][24],past[2][24],power[30],raw[30];
 unsigned long long frames;
 unsigned step,count,pos,filled;
 double sum,squares,maxPeak,held,clipTimes[8];
 bool clipping;
 unsigned clips;
} LoudMeter;
static void initLoud(LoudMeter *m,double rate){
 m->step=lround(rate/10);
 for(int c=0;c<2;c++){
  double k=tan(M_PI*1681.974450955533/rate),q=.7071752369554196;
  double h=pow(10,3.999843853973347/20),b=pow(h,.4996667741545416);
  double a=1+k/q+k*k;
  m->shelf[c]=(Biquad){(h+b*k/q+k*k)/a,2*(k*k-h)/a,(h-b*k/q+k*k)/a,2*(k*k-1)/a,(1-k/q+k*k)/a};
  k=tan(M_PI*38.13547087602444/rate);q=.5003270373238773;
  a=1+k/q+k*k;
  m->high[c]=(Biquad){1,-2,1,2*(k*k-1)/a,(1-k/q+k*k)/a};
 }
 for(int phase=0;phase<3;phase++){
  double sum=0;
  for(int i=0;i<24;i++){
   double x=M_PI*(i-11-(phase+1)*.25);
   sum+=m->kernel[phase][i]=sin(x)/x*(.42+.5*cos(x/12)+.08*cos(x/6));
  }
  for(int i=0;i<24;i++)m->kernel[phase][i]/=sum;
 }
}
static void feedLoud(LoudMeter *m,const float *data,unsigned frames,int source){
 int channels=source>=2?2:1;
 for(unsigned n=0;n<frames;n++){
  double peak=0;
  for(int c=0;c<channels;c++){
   double x=data[2*n+(channels==1?source:c)];
   double y=tickFilter(&m->high[c],tickFilter(&m->shelf[c],x));
   m->sum+=y*y;m->squares+=x*x/channels;
   double *past=m->past[c];
   memmove(past+1,past,23*sizeof(double));past[0]=x;
   peak=fmax(peak,fabs(past[11]));
   for(int j=0;j<3;j++){
    double v=0;
    for(int i=0;i<24;i++)v+=past[i]*m->kernel[j][i];
    peak=fmax(peak,fabs(v));
   }
  }
  if(peak>=1&&!m->clipping)m->clipTimes[m->clips++%8]=m->frames/(10.*m->step);
  m->clipping=peak>=1;
  m->maxPeak=fmax(m->maxPeak,peak);m->held=fmax(m->held,peak);
  m->frames++;
  if(++m->count==m->step){
   m->power[m->pos]=m->sum/m->step;m->raw[m->pos]=m->squares/m->step;
   m->pos=(m->pos+1)%30;
   if(m->filled<30)m->filled++;
   m->sum=m->squares=0;m->count=0;
  }
 }
}
static double powerDB(double x){return x>1e-12?10*log10(x):-INFINITY;}
static LoudReading readLoud(LoudMeter *m){
 double power=0,raw=0,total=0;
 for(int j=0;j<30;j++){
  int i=(m->pos+29-j)%30;
  total+=m->power[i];
  if(j<4){power+=m->power[i];raw+=m->raw[i];}
 }
 LoudReading v={m->filled>=4?powerDB(power/4)-.691:-INFINITY,
  m->filled==30?powerDB(total/30)-.691:-INFINITY,m->filled>=4?powerDB(raw/4):-INFINITY,
  powerDB(m->maxPeak*m->maxPeak),powerDB(m->held*m->held),
  m->clips?m->clipTimes[(m->clips-1)%8]:0,m->clips};
 m->maxPeak=0;return v;
}
