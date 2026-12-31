#pragma once
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/usb/IOUSBLib.h>
#include <IOKit/IOCFPlugIn.h>
#include <stdio.h>
typedef IOUSBDeviceInterface500 **Forte;
static const int forteIDs[]={0x1235,0x8010};
static io_service_t forteService(void){
 CFMutableDictionaryRef match=IOServiceMatching("IOUSBHostDevice");
 CFStringRef keys[]={CFSTR("idVendor"),CFSTR("idProduct")};
 for(int i=0;i<2;i++){CFNumberRef n=CFNumberCreate(NULL,kCFNumberIntType,forteIDs+i);CFDictionarySetValue(match,keys[i],n);CFRelease(n);}
 return IOServiceGetMatchingService(kIOMainPortDefault,match);
}
// Detect a physical replug without issuing another control request.
static uint64_t attachmentID(void){
 io_service_t s=forteService();
 uint64_t identity=0;
 if(s){IORegistryEntryGetRegistryEntryID(s,&identity);IOObjectRelease(s);}
 return identity;
}
static Forte connectForte(void){
 io_service_t s=forteService();
 if(!s)return NULL;
 IOCFPlugInInterface **p=NULL; SInt32 score=0; Forte d=NULL;
 IOReturn e=IOCreatePlugInInterfaceForService(s,kIOUSBDeviceUserClientTypeID,kIOCFPlugInInterfaceID,&p,&score);
 IOObjectRelease(s);
 if(e||!p){fprintf(stderr,"plugin %x\n",e);return NULL;}
 (*p)->QueryInterface(p,CFUUIDGetUUIDBytes(kIOUSBDeviceInterfaceID500),(LPVOID*)&d);
 (*p)->Release(p);
 if(d){UInt16 v=0,b=0;(*d)->GetDeviceVendor(d,&v);(*d)->GetDeviceProduct(d,&b);if(v!=forteIDs[0]||b!=forteIDs[1]){(*d)->Release(d);return NULL;}}
 return d;
}
#include "usb_timing.h"
static IOReturn statusForte(Forte d,UInt16 *s){
 // Only status reads use the system timeout, as in ForteDaemon.
 IOUSBDevRequest r={0xa1,3,3,0x3c00,36,s,0};
 IOUSBDevRequestTO logRequest={r.bmRequestType,r.bRequest,r.wValue,r.wIndex,r.wLength,r.pData,0,0,0};
 IOReturn e=timedUSBRequest(d,&logRequest,"status",&r);
 return e?e:r.wLenDone==36?0:kIOReturnUnderrun;
}
