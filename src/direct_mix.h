#pragma once
#include "mix_math.h"
#include <stdbool.h>
#include <string.h>

// No I/O here. The reference is independent of USB GET and stays immutable.
typedef struct {
 bool link;
 unsigned enabled[2]; // Main, HP. Bit 0 = Input 1.
 int16_t level[2][2];
} DirectSettings;
typedef struct { unsigned char cell; int16_t before,after; } DirectStep;
typedef struct { DirectStep step[8]; unsigned count; } DirectPlan;

static inline bool validRoutes(const Matrix *m){
 unsigned seen=0;
 for(int s=0;s<6;s++){
  int id=m->route[s];
  if(id<0||id>=6||(seen&(1u<<id)))return false;
  seen|=1u<<id;
  for(int b=0;b<4;b++)if(m->gain[s][b]>0)return false;
 }
 return seen==63;
}

static inline bool directTarget(const MixState *ref,DirectSettings x,Matrix *out){
 if(!validRoutes(&ref->base)||ref->mono>3)return false;
 MixState work=*ref;
 for(int p=0;p<2;p++){
  if(x.enabled[p]>3)return false;
  for(int s=0;s<6;s++){
   int i=work.base.route[s]-4;
   if(i<0)continue;
   int g=x.level[p][i];
   if(g>0||g<=INT16_MIN+1542)return false;
   for(int side=0;side<2;side++)
    work.base.gain[s][2*p+side]=x.link?(side==i?g:INT16_MIN):g-1542;
  }
 }
 *out=audibleMix(&work);
 for(int s=0;s<6;s++){
  int i=out->route[s]-4;
  if(i<0)continue;
  for(int p=0;p<2;p++)if(!(x.enabled[p]&(1u<<i)))
   out->gain[s][2*p]=out->gain[s][2*p+1]=INT16_MIN;
 }
 return true;
}

static inline bool directPlan(const Matrix *from,const Matrix *to,DirectPlan *result){
 *result=(DirectPlan){0};
 if(!validRoutes(from)||!validRoutes(to)||memcmp(from->route,to->route,sizeof from->route))return false;
 DirectPlan plan={0};
 for(int pass=0;pass<2;pass++)for(int s=0;s<6;s++)for(int b=0;b<4;b++){
  int16_t a=from->gain[s][b],z=to->gain[s][b];
  if(a==z||(z>a)!=pass)continue;
  if(from->route[s]<4||plan.count>=8)return false;
  plan.step[plan.count++]=(DirectStep){4*s+b,a,z};
 }
 *result=plan;
 return true;
}
