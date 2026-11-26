// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include "PianoAdsp.h"

class ErhaiAdsp : public IOService {
    OSDeclareDefaultStructors(ErhaiAdsp);
public:
    bool start(IOService *provider) override {
        if (!IOService::start(provider)) return false;
        piano_adsp_start();
        registerService();
        return true;
    }
};
OSDefineMetaClassAndStructors(ErhaiAdsp, IOService)
