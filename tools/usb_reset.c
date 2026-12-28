// Re-enumerates the board's USB port when macOS stops talking to it (no unplugging).  clang tools/usb_reset.c -framework IOKit -framework CoreFoundation -o build/usb_reset && build/usb_reset
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/usb/IOUSBLib.h>
#include <stdio.h>
int main(){ CFMutableDictionaryRef m=IOServiceMatching("IOUSBHostDevice"); int v=0x303a,p=0x1001; CFDictionarySetValue(m,CFSTR("idVendor"),CFNumberCreate(0,kCFNumberIntType,&v)); CFDictionarySetValue(m,CFSTR("idProduct"),CFNumberCreate(0,kCFNumberIntType,&p));
 io_iterator_t it; IOServiceGetMatchingServices(kIOMainPortDefault,m,&it); io_service_t d; int n=0; while((d=IOIteratorNext(it))){ n++; IOCFPlugInInterface**pl; SInt32 sc; kern_return_t k=IOCreatePlugInInterfaceForService(d,kIOUSBDeviceUserClientTypeID,kIOCFPlugInInterfaceID,&pl,&sc); if(k){printf("plugin %x\n",k);continue;}
  IOUSBDeviceInterface187**dv; (*pl)->QueryInterface(pl,CFUUIDGetUUIDBytes(kIOUSBDeviceInterfaceID187),(void**)&dv); k=(*dv)->USBDeviceOpenSeize(dv); printf("open %x\n",k); k=(*dv)->USBDeviceReEnumerate(dv,0); printf("reenumerate %x\n",k); (*dv)->USBDeviceClose(dv);} printf("devices %d\n",n);}
