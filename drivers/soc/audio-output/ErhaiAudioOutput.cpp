// SPDX-License-Identifier: BSD-2-Clause-Patent
// Attach the pinned native audio device frontend to Erhai's ready PCM transport.
#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <libkern/c++/OSBoolean.h>
#include "AudioPcm.h"

class ErhaiAudioOutput : public IOService {
    OSDeclareDefaultStructors(ErhaiAudioOutput)
public:
    bool start(IOService *provider) override {
        if (!IOService::start(provider) ||
            provider->getProperty("PlaybackTransportReady") != kOSBooleanTrue) return false;
        const PianoPcmTransport *transport = piano_pcm_dsp();
        if (!transport) return false;
        int devices = piano_audio_devices_attach(transport);
        IOLog("ErhaiAudioOutput: native output attach %d, stage %d\n", devices,
              piano_audio_devices_stage());
        return devices == 1;
    }
};
OSDefineMetaClassAndStructors(ErhaiAudioOutput, IOService)
