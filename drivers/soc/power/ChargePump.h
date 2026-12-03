// SPDX-License-Identifier: BSD-2-Clause-Patent
// The seam between the charge model and the charge pump session: what the
// session reports each tick and what the model wants from it. It follows the
// four calls between the battery manager and the pump driver of the Linux
// port (serial session, probe status, buck sample, detach).
#pragma once
#include <stdint.h>

namespace erhaipower {
// What the pump session reports each tick (the serial fields of the Linux
// probe status).
struct PumpStatus {
    bool ready = false;            // both pumps, the interrupt and the D+/D- switch are there
    bool responded = false;        // the adapter answered SVOOC during this attachment
    bool delivering = false;       // handshake done, the pump delivers or is about to
    bool needsBuckOff = false;     // the curve went out: the buck must be suspended (ICL 0)
    bool buckReady = false;        // a qualifying buck sample was received
    bool blocked = false;          // the connector is too hot: no pump
    bool faulted = false;          // a protection ended the pump path for this attachment
    enum End : uint8_t { Running, Idle, Declined, Tail, Failed } end = Idle;
    // Running: a session is open or still closing (the stop fence included).
    // Once closed, end keeps the result of that session until the next one
    // opens or the attachment ends; Idle when there is none. So the session
    // is closed exactly when end != Running. end != Running also means the
    // pumps are off: their stop was acknowledged or their watchdog expired.
    // Returning D+/D- to the SoC can still show Running for a while after a
    // session that ended itself is withdrawn; that does not affect the power path.
    // Declined: not an SVOOC adapter. Tail: normal end or hand-over, the buck
    // tail follows. Failed: this session failed; it may be tried again.
    uint32_t seen = 0;             // PumpWant::sequence of the want the last step() ran with
    bool sourceLost = false;       // the session that gave end its result ended after VBUS had gone (the source's reset)
};
// What the model wants from the pump session each tick.
struct PumpWant {
    bool session = false;          // keep a session open (opened on the rising edge, closed on the falling one)
    bool buckSampled = false;      // the firmware acknowledged ICL = 0 and buckUA is valid
    int32_t buckUA = 0;            // USB_CURR_NOW read after that acknowledgement
    bool online = false;           // the model still sees this attachment (reset hold included)
    uint32_t attachment = 0;       // advanced when the model ends an attachment; the session detaches on a change
    uint32_t sequence = 0;         // advanced on each change of session or attachment: a report answers this want once seen matches it
};

// Field-wise equality: a change on either side wakes the other side.
inline bool operator==(const PumpStatus &a, const PumpStatus &b) {
    return a.ready == b.ready && a.responded == b.responded && a.delivering == b.delivering &&
        a.needsBuckOff == b.needsBuckOff && a.buckReady == b.buckReady && a.blocked == b.blocked &&
        a.faulted == b.faulted && a.end == b.end && a.seen == b.seen && a.sourceLost == b.sourceLost;
}
inline bool operator!=(const PumpStatus &a, const PumpStatus &b) { return !(a == b); }
inline bool operator==(const PumpWant &a, const PumpWant &b) {
    return a.session == b.session && a.buckSampled == b.buckSampled && a.buckUA == b.buckUA &&
        a.online == b.online && a.attachment == b.attachment && a.sequence == b.sequence;
}
inline bool operator!=(const PumpWant &a, const PumpWant &b) { return !(a == b); }
}
