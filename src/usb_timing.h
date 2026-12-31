#pragma once
#include <os/log.h>
#include <time.h>
#include <stdatomic.h>

// Uptime excludes sleep. Only measure the driver call, not pacing or logging.
// Keep the original return value and let each caller handle short transfers.
static IOReturn timedUSBRequest(Forte d, IOUSBDevRequestTO *r, const char *operation, IOUSBDevRequest *plain){
 static _Atomic unsigned sequence;
 unsigned seq=atomic_fetch_add_explicit(&sequence,1,memory_order_relaxed)+1;
 uint64_t start=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
 IOReturn result=plain?(*d)->DeviceRequest(d,plain):(*d)->DeviceRequestTO(d,r);
 uint64_t end=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
 if(plain)r->wLenDone=plain->wLenDone;
 os_log(OS_LOG_DEFAULT,
   "Forte USB seq=%{public}u op=%{public}s start_ns=%{public}llu end_ns=%{public}llu elapsed_us=%{public}llu type=%{public}02x req=%{public}02x index=%{public}04x value=%{public}04x bytes=%{public}u/%{public}u result=%{public}08x",
   seq,operation,(unsigned long long)start,(unsigned long long)end,
   (unsigned long long)((end-start)/1000), (unsigned)r->bmRequestType,
   (unsigned)r->bRequest,(unsigned)r->wIndex,(unsigned)r->wValue,
   (unsigned)r->wLenDone,(unsigned)r->wLength,(unsigned)result);
 return result;
}

static IOReturn timedUSB(Forte d, IOUSBDevRequestTO *r, const char *operation){
 return timedUSBRequest(d,r,operation,NULL);
}
