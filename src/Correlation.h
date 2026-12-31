#pragma once
typedef struct {double phase,mid,side;bool valid;} StereoReading;
typedef struct {double ll,rr,lr;} StereoPower;
typedef struct {
 StereoPower bins[8],sum,current;
 unsigned step,count,pos,filled;
} StereoMeter;
static void feedStereo(StereoMeter *m,const float *x,unsigned n){
 for(unsigned i=0;i<n;i++){
  double l=x[2*i],r=x[2*i+1];
  m->current.ll+=l*l;m->current.rr+=r*r;m->current.lr+=l*r;
  if(++m->count==m->step){
   StereoPower old=m->bins[m->pos];
   m->sum.ll+=m->current.ll-old.ll;
   m->sum.rr+=m->current.rr-old.rr;
   m->sum.lr+=m->current.lr-old.lr;
   m->bins[m->pos]=m->current;m->current=(StereoPower){0};
   m->pos=(m->pos+1)%8;m->count=0;
   if(m->filled<8)m->filled++;
  }
 }
}
static StereoReading readStereo(StereoMeter *m){
 StereoPower v=m->sum;
 double n=m->filled*m->step;
 bool ok=n>0&&v.ll>n*1e-10&&v.rr>n*1e-10;
 double phase=ok?fmin(1,fmax(-1,v.lr/sqrt(v.ll*v.rr))):0;
 double scale=.25/fmax(1,n);
 return (StereoReading){phase,powerDB((v.ll+v.rr+2*v.lr)*scale),powerDB((v.ll+v.rr-2*v.lr)*scale),ok};
}
