// SPDX-License-Identifier: BSD-2-Clause-Patent
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

// Policy for automatically showing macOS's Accessibility Keyboard when neither
// the magnetic cover nor an external physical keyboard is attached.
enum ErhaiOskAction {
    ERHAI_OSK_NONE = 0,
    ERHAI_OSK_SHOW = 1,
    ERHAI_OSK_HIDE = 2,
};

enum {
    ERHAI_ASSISTIVE_NONE = 0,
    ERHAI_ASSISTIVE_SWITCH = 1,
    ERHAI_ASSISTIVE_KEYBOARD = 2,
};

typedef struct {
    bool initialized;
    bool coverAttached;
    unsigned externalCount;
    bool lastHasKeyboard;
} ErhaiOskPolicy;

typedef struct {
    enum ErhaiOskAction action;
    bool setControlType;
    long controlType;
    bool hasKeyboard;
    const char *reason;
} ErhaiOskDecision;

static inline void erhai_osk_init(ErhaiOskPolicy *p) {
    memset(p, 0, sizeof(*p));
}

static inline bool erhai_osk_streq(const char *a, const char *b) {
    return a && b && strcmp(a, b) == 0;
}

// Classify a keyboard-capable IOHIDDevice (usage page 0x01, usage 0x06).
// Exclude the tablet's own pogo cover HID (tracked via ErhaiKeyboard's
// piano-keyboard-attached property), built-in/debug HID services, and virtual
// software keyboards so only real external USB/Bluetooth keyboards suppress OSK.
static inline bool erhai_osk_is_external_keyboard(const char *ioClass,
                                                  uint32_t vendorId,
                                                  uint32_t productId,
                                                  const char *transport,
                                                  bool hasKeyboardUsage) {
    if (!hasKeyboardUsage) return false;
    if (erhai_osk_streq(ioClass, "ErhaiCoverHID") ||
        erhai_osk_streq(ioClass, "PianoUsbHID") ||
        erhai_osk_streq(ioClass, "PianoHIDDevice") ||
        erhai_osk_streq(ioClass, "ErhaiStylusHID") ||
        erhai_osk_streq(ioClass, "ErhaiTouchScreenHID")) {
        return false;
    }
    // Project-internal virtual/board HID vendor ID.
    if (vendorId == 0x1af4u) return false;
    // Pogo cover over serial; the same cover paired over Bluetooth uses a non-Serial transport.
    if (vendorId == 0x22d9u && productId == 0x3869u && erhai_osk_streq(transport, "Serial")) {
        return false;
    }
    // Software/virtual HID keyboards must not hide the on-screen keyboard.
    if (erhai_osk_streq(transport, "Virtual")) return false;
    return true;
}

static inline ErhaiOskDecision erhai_osk_evaluate(ErhaiOskPolicy *p,
                                                  bool coverAttached,
                                                  unsigned externalCount,
                                                  bool oskEnabled,
                                                  long assistiveType) {
    p->coverAttached = coverAttached;
    p->externalCount = externalCount;
    const bool hasKeyboard = coverAttached || externalCount > 0;
    ErhaiOskDecision out = {ERHAI_OSK_NONE, false, assistiveType, hasKeyboard, "unchanged"};
    const bool wasInit = p->initialized;
    const bool changed = !wasInit || (hasKeyboard != p->lastHasKeyboard);
    p->initialized = true;
    p->lastHasKeyboard = hasKeyboard;
    if (!changed) return out;

    // Never interfere when Switch Control is active.
    if (assistiveType == ERHAI_ASSISTIVE_SWITCH) {
        out.reason = "switch-control-active";
        return out;
    }

    if (!hasKeyboard) {
        const bool needType = (assistiveType >= 0 && assistiveType != ERHAI_ASSISTIVE_KEYBOARD);
        if (oskEnabled && !needType) {
            out.reason = wasInit ? "already-shown" : "startup-already-shown";
            return out;
        }
        out.action = ERHAI_OSK_SHOW;
        out.setControlType = needType;
        out.controlType = ERHAI_ASSISTIVE_KEYBOARD;
        out.reason = wasInit ? "keyboard-removed" : "startup-no-keyboard";
        return out;
    }

    if (!oskEnabled) {
        out.reason = wasInit ? "already-hidden" : "startup-already-hidden";
        return out;
    }
    out.action = ERHAI_OSK_HIDE;
    out.reason = wasInit ? "keyboard-present" : "startup-keyboard-present";
    return out;
}

#ifdef __cplusplus
}
#endif
