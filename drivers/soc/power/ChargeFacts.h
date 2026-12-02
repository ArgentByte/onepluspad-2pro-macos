// SPDX-License-Identifier: BSD-2-Clause-Patent
// One charge decision's inputs and the source they describe. The source
// rules follow qcom_battmgr.c at yzddmr6/linux-sm8750@923afcd8b90b: the
// adapter type is USB property 7 (USB_ADAP_TYPE), never property 6, and the
// Type-C partner's PD capabilities are the stronger evidence for a fixed PDO.
#pragma once
#include <stdint.h>

namespace erhaipower {
struct Facts {
    struct {
        bool known = false;
        int mv = 0, ma = 0;          // cell voltage; current, charging positive
        int temp = 0;                // 0.1 C
        unsigned capacity = 0;       // 0.01 %
        int cycles = 0;
        bool qualified = false;      // OPLUS gauge auth == 1 and hmac == 1
        bool fccKnown = false, fccMaxKnown = false, enableKnown = false;
        uint32_t fccUA = 0, fccMaxUA = 0; // battery properties 10 and 11, uA
        uint32_t enable = 0;              // battery property 24 read back
    } battery;
    struct {
        bool known = false, online = false;
        uint32_t vbusUV = 0, adapterType = 0, iclUA = 0; // USB properties 1, 7, 5
    } usb;
    struct {
        bool known = false;          // UCSI connector status is fresh
        bool connected = false, sink = false, pd = false;
        unsigned pdos = 0;
        uint32_t pdo[7] = {};
    } port;
    unsigned limit = 0;              // user end threshold in %, 0 or 80
    bool stop = false;               // the driver is stopping
};

struct Source {
    bool online = false, computerPort = false, portKnown = false, pd = false;
    bool listed = false;             // a source list starting with vSafe5V is known
    uint32_t fixedUA = 0;            // current of the board's fixed PDO, 0 none
};

inline bool fixedPdo(uint32_t pdo, uint32_t mv) {
    return !(pdo >> 30) && ((pdo >> 10) & 1023u) * 50u == mv && (pdo & 1023u);
}

inline Source classify(const Facts &f, uint32_t fixedMv) {
    Source s;
    // The tablet must be the sink: as a USB host it charges nothing.
    s.online = f.usb.known && f.usb.online && !(f.port.known && !(f.port.connected && f.port.sink));
    // POWER_SUPPLY_USB_TYPE_SDP (1) and _CDP (3). PD_SDP (17) is a PD source.
    s.computerPort = s.online && (f.usb.adapterType == 1 || f.usb.adapterType == 3);
    s.pd = f.port.connected && f.port.sink && f.port.pd;
    // A PD source whose list could not be read (the firmware list publishes
    // as empty) is not known: an empty list is no evidence about 9 V.
    s.portKnown = f.port.known && !(s.pd && !f.port.pdos);
    if (!s.portKnown) { s.pd = false; return s; }
    // The mandatory first object must be vSafe5V. Never infer a fixed
    // voltage from a programmable range.
    if (!s.pd || !f.port.pdos || f.port.pdos > 7 || !fixedPdo(f.port.pdo[0], 5000)) return s;
    s.listed = true;
    for (unsigned i = 0; i < f.port.pdos; ++i)
        if (fixedPdo(f.port.pdo[i], fixedMv)) { s.fixedUA = (f.port.pdo[i] & 1023u) * 10000u; break; }
    return s;
}
}
