// SPDX-License-Identifier: BSD-2-Clause-Patent
// Port-state adapter for the SM8750 DisplayPort models; no MMIO or mux writes.
#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <PianoAdspContract.h>
#include "DpPort.h"
class PianoDp : public IOService {
    OSDeclareDefaultStructors(PianoDp)
    pianodp::PortState ports[pianodp::kPorts];
    static void event(void *ctx, const PianoPortEvent *raw) {
        auto *self = static_cast<PianoDp *>(ctx);
        auto e = pianodp::decodePortEvent(raw->data, raw->length);
        if (!e.valid) return;
        auto &state = self->ports[e.port];
        pianodp::portStep(state, e);
        auto plan = pianodp::plugPlan(state);
        self->setProperty("HPD", state.hpd ? kOSBooleanTrue : kOSBooleanFalse);
        self->setProperty("AltMode", state.dp ? kOSBooleanTrue : kOSBooleanFalse);
        self->setProperty("LaneCount", plan.lanes, 32);
        self->setProperty("Orientation", state.orientation, 32);
        auto mux = pianodp::wcdPlan(state.dp, plan.usb3, state.orientation);
        self->setProperty("SBUPlanValid", (mux.valid && (!state.dp || plan.drive)) ? kOSBooleanTrue : kOSBooleanFalse);
    }
public:
    bool start(IOService *provider) override {
        if (!IOService::start(provider)) return false;
        static const PianoPortClient client = {event};
        if (piano_port_events(&client, this) < 0) return false;
        retain(); // PortEvents has no unregister API; callback owner is resident.
        registerService();
        return true;
    }
};
OSDefineMetaClassAndStructors(PianoDp, IOService)
