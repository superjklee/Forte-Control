#pragma once
#include <stdint.h>
#include <math.h>
// UAC2 matrix: six source slots and four output buses, signed 8.8 dB.
typedef struct {
 int16_t route[6],gain[6][4];
} Matrix;

// Keep a non-destructive mix in memory. A solo mask takes precedence over mute.
typedef struct {
 Matrix base;
 unsigned mute[2],solo[2];
 unsigned mono;
} MixState;

static int16_t monoGain(int16_t left,int16_t right){
 if(left==right)return left;
 double a=left==INT16_MIN?0:pow(10.,left/5120.);
 double b=right==INT16_MIN?0:pow(10.,right/5120.);
 double sum=5120.*log10((a+b)/2.);
 return sum<=INT16_MIN?INT16_MIN:(int16_t)lrint(sum);
}

static Matrix audibleMix(const MixState *state){
 Matrix result=state->base;
 for(int pair=0;pair<2;pair++){
  unsigned silent=state->solo[pair]?~state->solo[pair]:state->mute[pair];
  for(int i=0;i<6;i++){
   int16_t *g=result.gain[i]+pair*2;
   if(silent&(1u<<i))g[0]=g[1]=INT16_MIN;
   else if(state->mono&(1u<<pair))g[0]=g[1]=monoGain(g[0],g[1]);
  }
 }
 return result;
}

