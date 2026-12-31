#pragma once
// A blank GET can mask live stereo. Explicitly program both sides, including
// the silent cells. Never use the stale cache or touch Direct or masters.
static IOReturn muted81(Forte d){
 if(!mixConnection||attachmentID()!=mixConnection)return kIOReturnNoDevice;
 int16_t values[4];
 IOReturn e=readAll(d,values);
 if(e)return e;
 if(attachmentID()!=mixConnection)return kIOReturnNoDevice;
 for(int i=0;i<4;i++)if(values[i]!=INT16_MIN)return kIOReturnNotPermitted;
 return 0;
}
static BOOL standardSubset81(const Matrix *m){
 if(!mix72Valid(m))return NO;
 for(int i=0;i<4;i++)for(int b=0;b<4;b++)
  if(m->gain[i][b]!=INT16_MIN&&(i%2!=b%2||m->gain[i][b]!=0))return NO;
 return YES;
}
static IOReturn stereo81(Forte d,Matrix *state){
 if(!standardSubset81(state))return kIOReturnBadArgument;
 Matrix fresh;
 IOReturn e=fetch72(d,&fresh);
 if(e)return e;
 if(memcmp(state,&fresh,sizeof fresh))return kIOReturnNotReady;
 for(int pass=0;pass<2;pass++)for(int i=0;i<4;i++)for(int b=0;b<4;b++){
  if((i%2==b%2)!=pass)continue;
  int16_t route,prior,value=pass?0:INT16_MIN,back;
  if((e=matrixTransfer(d,i,4,&route,0)))return e;
  if(route!=i)return kIOReturnNotReady;
  if((e=matrixTransfer(d,i,b,&prior,0)))return e;
  if(prior!=state->gain[i][b])return kIOReturnNotReady;
  if((e=muted81(d)))return e;
  if((e=matrixTransfer(d,i,b,&value,1)))return e;
  if((e=matrixTransfer(d,i,b,&back,0)))return e;
  if(back!=value)return kIOReturnIOError;
  state->gain[i][b]=back;
 }
 if((e=fetch72(d,&fresh)))return e;
 if(memcmp(state,&fresh,sizeof fresh))return kIOReturnNotReady;
 return muted81(d);
}
