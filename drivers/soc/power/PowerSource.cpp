// SPDX-License-Identifier: BSD-2-Clause-Patent
// Adapted from UniXNU-xiaomipad8pro PianoBattery.cpp, commit 3365412e.
// Copyright (c) 2026 Leo Zhang. The OPLUS fields report the complete pack.
#include "PowerSource.h"
#include <IOKit/IOLib.h>
#include <IOKit/pwr_mgt/IOPM.h>
#include <IOKit/pwr_mgt/IOPMPowerSource.h>
#include <kern/clock.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSSymbol.h>

class AppleSmartBattery : public IOPMPowerSource {
    OSDeclareDefaultStructors(AppleSmartBattery)
    void property(const char *name, OSObject *value) {
        const OSSymbol *key = OSSymbol::withCString(name);
        if (key && value) setPSProperty(key, value);
        OSSafeReleaseNULL(key);
    }
    void number(const char *name, int64_t value) {
        OSNumber *n = OSNumber::withNumber((uint64_t)value, 32);
        property(name, n);
        OSSafeReleaseNULL(n);
    }
    static void adapterNumber(OSDictionary *dict, const char *name, uint32_t value) {
        OSNumber *n = OSNumber::withNumber(value, 32);
        if (n) { dict->setObject(name, n); n->release(); }
    }
public:
    void adapter(const PianoChargeContract *contract, uint64_t now) {
        OSDictionary *details = OSDictionary::withCapacity(3);
        if (!details) return;
        bool known = contract && piano_contract_fresh(contract, now);
        if (known) {
            adapterNumber(details, kIOPMPSAdapterDetailsVoltage, contract->mv);
            adapterNumber(details, kIOPMPSAdapterDetailsAmperageKey, contract->ma);
            adapterNumber(details, kIOPMPSAdapterDetailsWattsKey, (uint64_t)contract->mv * contract->ma / 1000000);
        }
        property("AdapterContractKnown", known ? kOSBooleanTrue : kOSBooleanFalse);
        property(kIOPMPSAdapterDetailsKey, details);
        property("AppleRawAdapterDetails", details);
        details->release();
    }
    void apply(const PbmState &b, const PianoChargeContract &c, uint64_t now) {
        const int32_t *v = b.value;
        const bool online = v[PbmUsbOnline] != 0;
        const int64_t net = -(int64_t)v[PbmCurrent];
        const bool charging = online && v[PbmStatus] == 1 && net > 0;
        setBatteryInstalled(v[PbmPresent] != 0);
        setExternalConnected(online);
        setExternalChargeCapable(online && ((pagani_bm_has(&b, PbmUsbCurrent) && v[PbmUsbCurrent] > 0)
            || (pagani_bm_has(&b, PbmUsbCurrentMax) && v[PbmUsbCurrentMax] > 0)
            || charging || (piano_contract_status_fresh(&c, now) && c.connected && c.sink)));
        setIsCharging(charging);
        setCurrentCapacity((v[PbmCapacity] + 50) / 100);
        setMaxCapacity(100);
        setVoltage(v[PbmVoltage] / 1000);
        setAmperage((int)(net / 1000));
        number("InstantAmperage", net / 1000);
        number("Temperature", v[PbmTemperature]);
        if (OSDictionary *batteryData = OSDictionary::withCapacity(3)) {
            adapterNumber(batteryData, "Temperature", (uint32_t)v[PbmTemperature]);
            adapterNumber(batteryData, "Voltage", (uint32_t)(v[PbmVoltage] / 1000));
            adapterNumber(batteryData, "StateOfCharge", (uint32_t)((v[PbmCapacity] + 50) / 100));
            property("BatteryData", batteryData);
            batteryData->release();
        }
        number("DesignCapacity", v[PbmDesign] / 1000);
        number("AppleRawCurrentCapacity", v[PbmChargeCounter] / 1000);
        number("AppleRawMaxCapacity", v[PbmFull] / 1000);
        number("NominalChargeCapacity", v[PbmFull] / 1000);
        if (pagani_bm_has(&b, PbmCycles) && v[PbmCycles] >= 0) setCycleCount(v[PbmCycles]);
        const auto minutes = [&](int f) {
            return pagani_bm_has(&b, f) && v[f] >= 0 ? v[f] / 60 : 0xffff;
        };
        int toFull = minutes(PbmTimeToFull), toEmpty = minutes(PbmTimeToEmpty);
        number("AvgTimeToFull", toFull);
        number("AvgTimeToEmpty", toEmpty);
        setTimeRemaining(charging ? toFull : net < 0 ? toEmpty : 0xffff);
        property("FullyCharged", v[PbmStatus] == 4 ? kOSBooleanTrue : kOSBooleanFalse);
        property("AppleRawExternalConnected", online ? kOSBooleanTrue : kOSBooleanFalse);
        property("built-in", kOSBooleanTrue);
        property("TelemetryValid", kOSBooleanTrue);
        adapter(online ? &c : nullptr, now);
        clock_sec_t sec; clock_usec_t usec;
        clock_get_calendar_microtime(&sec, &usec);
        if (sec > 0) number("UpdateTime", sec);
    }
    void stale() {
        property("TelemetryValid", kOSBooleanFalse);
        adapter(nullptr, 0);
        updateStatus();
    }
};
OSDefineMetaClassAndStructors(AppleSmartBattery, IOPMPowerSource)

namespace erhaipower {
static AppleSmartBattery *published;

void invalidate() { if (published) published->stale(); }

bool publish(IOService *owner, const PbmState &b, const PianoChargeContract &c, uint64_t now) {
    const int fields[] = {PbmStatus, PbmPresent, PbmCapacity, PbmVoltage, PbmCurrent, PbmTemperature,
                          PbmChargeCounter, PbmDesign, PbmFull, PbmUsbOnline};
    for (int field : fields) if (!pagani_bm_has(&b, field)) return false;
    if (b.value[PbmCapacity] < 0 || b.value[PbmCapacity] > 10000 || b.value[PbmFull] <= 0 ||
        b.value[PbmDesign] <= 0 || b.value[PbmChargeCounter] < 0 || b.value[PbmVoltage] <= 0)
        return false;
    if (published) {
        published->apply(b, c, now);
        published->updateStatus();
        return true;
    }
    AppleSmartBattery *battery = OSTypeAlloc(AppleSmartBattery);
    if (!battery || !battery->init()) { OSSafeReleaseNULL(battery); return false; }
    battery->apply(b, c, now);
    battery->updateStatus();
    if (!battery->attach(owner)) { battery->release(); return false; }
    published = battery;
    battery->registerService();
    return true;
}
}
