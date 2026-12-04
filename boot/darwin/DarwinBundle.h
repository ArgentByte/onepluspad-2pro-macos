// SPDX-License-Identifier: BSD-2-Clause-Patent
#pragma once
#include <Uefi.h>

struct mailbox;
struct boot_bundle;

// This tablet's identity from EFI/DARWIN/IDENTITY.BIN (layout in DarwinBundle.c). Present is FALSE when the file is
// missing or invalid; the device tree then keeps the build's placeholders.
typedef struct {
    BOOLEAN Present;
    UINT8 Ecid[8];      // the property bytes of /chosen/unique-chip-id
    UINT8 WifiMac[6];   // /chosen/mac-address-wifi0
} DEVICE_IDENTITY;

// Feeds the Gunyah watchdog: EFI_SUCCESS when the hypervisor accepted it.
EFI_STATUS DarwinPingWatchdog(VOID);

#define DARWIN_PREV_BUNDLE_PATH L"\\EFI\\DARWIN\\BOOT.PREV.BIN"

// Reads BundlePath (EFI/DARWIN/BOOT.BIN when NULL or empty) and the identity from the volume into allocated pages.
EFI_STATUS DarwinReadBundle(
    struct mailbox *Box,
    EFI_HANDLE VolumeHandle,
    CONST CHAR16 *BundlePath,
    const struct boot_bundle **Out,
    UINTN *OutPages,
    DEVICE_IDENTITY *Identity);
