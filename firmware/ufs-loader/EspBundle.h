// SPDX-License-Identifier: BSD-2-Clause-Patent
#pragma once
struct mailbox;
struct boot_bundle;

// This tablet's identity from EFI/DARWIN/IDENTITY.BIN (layout in EspBundle.c). Present is FALSE when the file is
// missing or invalid; the device tree then keeps the build's placeholders.
typedef struct {
    BOOLEAN Present;
    UINT8 Ecid[8];      // the property bytes of /chosen/unique-chip-id
    UINT8 WifiMac[6];   // /chosen/mac-address-wifi0
} DEVICE_IDENTITY;

EFI_STATUS UfsLoadEspBundle(struct mailbox *Box, const struct boot_bundle **Bundle, DEVICE_IDENTITY *Identity);
