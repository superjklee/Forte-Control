#pragma once
#include "direct_mix.h"
// Bits 0 and 1 enable the inputs on both pairs. Bit 2 links the preamps.
enum { D71Link=4, D71Unknown=-1, D71Blank=-2 };
typedef int (*D71IO)(void *,int,int,int16_t *); // route read, level read, level write
static Matrix d71Matrix(int mode){
 MixState ref={0};
 for(int i=0;i<6;i++)ref.base.route[i]=i;
 DirectSettings s={.link=!!(mode&D71Link),.enabled={mode&3,mode&3}};
 Matrix m={0};directTarget(&ref,s,&m);return m;
}
static int d71Read(D71IO io,void *ctx,Matrix *m){
 *m=d71Matrix(0);
 for(int i=0;i<6;i++){
  int16_t source=-1;
  if(io(ctx,0,i,&source)||source!=i)return -1;
 }
 for(int i=16;i<24;i++)if(io(ctx,1,i,&m->gain[i/4][i%4]))return -1;
 return 0;
}
static int d71Decode(const Matrix *m){
 for(int mode=0;mode<8;mode++){
  Matrix expected=d71Matrix(mode);
  if(!memcmp(&expected,m,sizeof expected))return mode?mode:D71Blank;
 }
 return D71Unknown;
}
// No implicit writes on open. Blank is only accepted for explicit silence.
static bool d71Change(D71IO io,void *ctx,int old,int next){
 bool silence=old==D71Blank&&next==0;
 if((!silence&&(old<0||old>7))||next<0||next>7)return false;
 Matrix a=d71Matrix(silence?0:old),b=d71Matrix(next),seen;
 DirectPlan plan;
 if(d71Read(io,ctx,&seen)||memcmp(&seen,&a,sizeof a)||!directPlan(&a,&b,&plan))return false;
 if(silence)for(int i=16;i<24;i++)plan.step[plan.count++]=(DirectStep){i,INT16_MIN,INT16_MIN};
 for(unsigned j=0;j<plan.count;j++){
  DirectStep t=plan.step[j];
  int16_t v;
  if(t.cell<16||t.cell>23||io(ctx,0,t.cell/4,&v)||v!=t.cell/4||
     io(ctx,1,t.cell,&v)||v!=t.before||io(ctx,2,t.cell,&t.after)||
     io(ctx,1,t.cell,&v)||v!=t.after)return false;
 }
 return !d71Read(io,ctx,&seen)&&!memcmp(&seen,&b,sizeof b);
}
