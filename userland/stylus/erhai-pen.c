// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <IOKit/IOKitLib.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
int main(int argc,char **argv){
    if(argc!=2 || (strcmp(argv[1],"on") && strcmp(argv[1],"off") && strcmp(argv[1],"status"))){
        fprintf(stderr,"Usage: erhai-pen status|on|off\n");return 2;
    }
    io_service_t device=IOServiceGetMatchingService(kIOMainPortDefault,IOServiceMatching("ErhaiTouchHID"));
    if(!device){fprintf(stderr,"Touch controller unavailable\n");return 1;}
    int result=0,change=strcmp(argv[1],"status")!=0,on=!strcmp(argv[1],"on");
    if(change){
        kern_return_t rc=IORegistryEntrySetCFProperty(device,CFSTR("ErhaiPenScan"),on?kCFBooleanTrue:kCFBooleanFalse);
        if(rc!=KERN_SUCCESS){fprintf(stderr,"Pen request failed: 0x%x\n",rc);result=1;goto done;}
    }
    for(unsigned attempt=0;attempt<(change?30u:1u);++attempt){
        CFTypeRef value=IORegistryEntryCreateCFProperty(device,CFSTR("ErhaiPenScan"),kCFAllocatorDefault,0);
        if(!value){fprintf(stderr,"Pen scan status unavailable\n");result=1;break;}
        int active=CFEqual(value,kCFBooleanTrue);CFRelease(value);
        if(!change || active==on){printf("%s\n",active?"on":"off");goto done;}
        usleep(20000);
    }
    if(change){fprintf(stderr,"Pen scan request was not confirmed\n");result=1;}
done:
    IOObjectRelease(device);return result;
}
