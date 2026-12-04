// SPDX-License-Identifier: BSD-2-Clause-Patent
// Host tests for erhai-osk automatic Accessibility Keyboard policy and HID keyboard classification.
#include "../OskPolicy.h"
#include <cassert>
#include <cstdio>
#include <cstring>

static void testDeviceClassification() {
    // Non-keyboard HID devices are always ignored.
    assert(!erhai_osk_is_external_keyboard("IOUSBHostHIDDevice", 0x046d, 0xc52b, "USB", false));

    // Built-in / board / debug HID services are excluded.
    assert(!erhai_osk_is_external_keyboard("ErhaiCoverHID", 0x22d9, 0x3869, "Serial", true));
    assert(!erhai_osk_is_external_keyboard("PianoUsbHID", 0x1af4, 0x5055, "USB", true));
    assert(!erhai_osk_is_external_keyboard("PianoHIDDevice", 0x1af4, 0x5042, "MMIO", true));
    assert(!erhai_osk_is_external_keyboard("ErhaiStylusHID", 0x1af4, 0x5055, "SPI", true));
    assert(!erhai_osk_is_external_keyboard("ErhaiTouchScreenHID", 0x1af4, 0x5453, "SPI", true));
    // Any device using project virtual VID 0x1af4 is excluded.
    assert(!erhai_osk_is_external_keyboard("IOHIDDevice", 0x1af4, 0x9999, "USB", true));
    // Pogo cover over Serial is excluded even under a generic class name.
    assert(!erhai_osk_is_external_keyboard("IOHIDDevice", 0x22d9, 0x3869, "Serial", true));
    // Software/virtual keyboards never suppress OSK.
    assert(!erhai_osk_is_external_keyboard("IOHIDUserDevice", 0x05ac, 0x024f, "Virtual", true));

    // Real external USB and Bluetooth keyboards ARE counted.
    assert(erhai_osk_is_external_keyboard("IOUSBHostHIDDevice", 0x05ac, 0x024f, "USB", true));
    assert(erhai_osk_is_external_keyboard("IOUSBHostHIDDevice", 0x3434, 0x0311, "USB", true));
    assert(erhai_osk_is_external_keyboard("IOBluetoothHIDDriver", 0x05ac, 0x029c, "Bluetooth", true));
    assert(erhai_osk_is_external_keyboard("IOHIDUserDevice", 0x046d, 0xb35b, "BluetoothLowEnergy", true));
    // OnePlus cover paired over Bluetooth when detached from pogo pins counts as an external keyboard.
    assert(erhai_osk_is_external_keyboard("IOBluetoothHIDDriver", 0x22d9, 0x3869, "Bluetooth", true));
    assert(erhai_osk_is_external_keyboard("IOHIDUserDevice", 0x22d9, 0x3869, "BluetoothLowEnergy", true));
}

static void testStartupAndCoverTransitions() {
    // Boot with cover attached and seeded OSK enabled -> hides OSK immediately.
    ErhaiOskPolicy p;
    erhai_osk_init(&p);
    ErhaiOskDecision d = erhai_osk_evaluate(&p, true, 0, true, ERHAI_ASSISTIVE_KEYBOARD);
    assert(d.action == ERHAI_OSK_HIDE && !d.setControlType && d.hasKeyboard);
    assert(std::strcmp(d.reason, "startup-keyboard-present") == 0);

    // Duplicate attached notification does not override manual user toggle (user opened OSK manually).
    d = erhai_osk_evaluate(&p, true, 0, true, ERHAI_ASSISTIVE_KEYBOARD);
    assert(d.action == ERHAI_OSK_NONE && std::strcmp(d.reason, "unchanged") == 0);

    // Cover detaches while OSK is currently off -> shows OSK and ensures AssistiveControlType=2 if unset.
    d = erhai_osk_evaluate(&p, false, 0, false, ERHAI_ASSISTIVE_NONE);
    assert(d.action == ERHAI_OSK_SHOW && d.setControlType && d.controlType == ERHAI_ASSISTIVE_KEYBOARD && !d.hasKeyboard);
    assert(std::strcmp(d.reason, "keyboard-removed") == 0);

    // Duplicate detached notification while user manually closed OSK -> respects user choice.
    d = erhai_osk_evaluate(&p, false, 0, false, ERHAI_ASSISTIVE_KEYBOARD);
    assert(d.action == ERHAI_OSK_NONE && std::strcmp(d.reason, "unchanged") == 0);

    // Cover re-attaches while OSK is on -> hides OSK.
    d = erhai_osk_evaluate(&p, true, 0, true, ERHAI_ASSISTIVE_KEYBOARD);
    assert(d.action == ERHAI_OSK_HIDE && d.hasKeyboard);
    assert(std::strcmp(d.reason, "keyboard-present") == 0);

    // Boot with no cover and OSK off -> shows OSK on startup.
    erhai_osk_init(&p);
    d = erhai_osk_evaluate(&p, false, 0, false, ERHAI_ASSISTIVE_KEYBOARD);
    assert(d.action == ERHAI_OSK_SHOW && !d.setControlType && !d.hasKeyboard);
    assert(std::strcmp(d.reason, "startup-no-keyboard") == 0);

    // Boot with no cover and OSK enabled but broken AssistiveControlType=0 -> repairs control type.
    erhai_osk_init(&p);
    d = erhai_osk_evaluate(&p, false, 0, true, ERHAI_ASSISTIVE_NONE);
    assert(d.action == ERHAI_OSK_SHOW && d.setControlType && d.controlType == ERHAI_ASSISTIVE_KEYBOARD);
}

static void testExternalKeyboardInteraction() {
    ErhaiOskPolicy p;
    erhai_osk_init(&p);

    // Start detached with no external keyboard -> OSK shown.
    ErhaiOskDecision d = erhai_osk_evaluate(&p, false, 0, false, ERHAI_ASSISTIVE_KEYBOARD);
    assert(d.action == ERHAI_OSK_SHOW);

    // Plug in USB keyboard -> hides OSK.
    d = erhai_osk_evaluate(&p, false, 1, true, ERHAI_ASSISTIVE_KEYBOARD);
    assert(d.action == ERHAI_OSK_HIDE && d.hasKeyboard);

    // Attach cover while USB keyboard is still plugged -> still has keyboard, no-op.
    d = erhai_osk_evaluate(&p, true, 1, false, ERHAI_ASSISTIVE_KEYBOARD);
    assert(d.action == ERHAI_OSK_NONE && d.hasKeyboard);

    // Detach cover while USB keyboard remains plugged -> stays hidden!
    d = erhai_osk_evaluate(&p, false, 1, false, ERHAI_ASSISTIVE_KEYBOARD);
    assert(d.action == ERHAI_OSK_NONE && d.hasKeyboard);

    // Unplug USB keyboard with cover detached -> shows OSK.
    d = erhai_osk_evaluate(&p, false, 0, false, ERHAI_ASSISTIVE_KEYBOARD);
    assert(d.action == ERHAI_OSK_SHOW && !d.hasKeyboard);
}

static void testSwitchControl() {
    // Switch Control (AssistiveControlType == 1) must never be clobbered on attach or detach.
    ErhaiOskPolicy p;
    erhai_osk_init(&p);
    ErhaiOskDecision d = erhai_osk_evaluate(&p, false, 0, false, ERHAI_ASSISTIVE_SWITCH);
    assert(d.action == ERHAI_OSK_NONE && !d.setControlType && std::strcmp(d.reason, "switch-control-active") == 0);
    d = erhai_osk_evaluate(&p, true, 0, true, ERHAI_ASSISTIVE_SWITCH);
    assert(d.action == ERHAI_OSK_NONE && !d.setControlType && std::strcmp(d.reason, "switch-control-active") == 0);
}

int main() {
    testDeviceClassification();
    testStartupAndCoverTransitions();
    testExternalKeyboardInteraction();
    testSwitchControl();
    std::puts("osk policy PASS");
    return 0;
}
