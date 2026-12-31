#pragma once
#include "direct_mix.h"

// Command packet in USB byte order. The input control surface cannot request a
// route, DAW, master, preamp, or ToHost change.
typedef struct { uint8_t setup[8],value[2]; } MonitorPacket;
static inline bool monitorPacket(const Matrix *signal,DirectStep change,MonitorPacket *packet){
 unsigned n=change.cell;
 if(n>=24||!validRoutes(signal)||signal->route[n/4]<4||
    signal->gain[n/4][n%4]!=change.before||change.after>0||
    change.before==change.after)return false;
 uint16_t raw=(uint16_t)change.after;
 *packet=(MonitorPacket){{0x21,1,n,1,0,0x3c,2,0},{raw&255,raw>>8}};
 return true;
}
