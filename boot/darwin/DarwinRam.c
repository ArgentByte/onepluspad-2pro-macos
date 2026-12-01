// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/HobLib.h>
#include <Library/PcdLib.h>
#include <Library/MemoryMapHelperLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include "BootArgs.h"
#include "WindowSize.h"
#include "ErhaiMemory.h"
#include "DarwinReaders.inc"
#include "MemoryHandoff.inc"
#include "Handoff.h"

#ifdef DARWIN_ESP
#include "EspBundle.h"
#endif

extern EFI_GUID gSiliciumEntryArgHobGuid;
VOID EFIAPI DarwinEnter(UINT64, UINT64, UINT64, UINT64, UINT64, UINT64);

static void failure(struct mailbox *box, const char *message)
{
    checkpoint(box, message);
    system_reset();
}

static void set_range(UINT8 *tree, UINTN offset, UINT64 base, UINT64 size)
{
    WriteUnaligned64((UINT64 *)(tree + offset), base);
    WriteUnaligned64((UINT64 *)(tree + offset + 8), size);
}

#ifdef DARWIN_ESP
// Replace a /chosen value of the same length in place; the tree's layout does not change. The checkpoint names the
// property, not the value: these identify the tablet.
static void set_chosen(struct mailbox *box, UINT8 *tree, CONST CHAR8 *name, CONST UINT8 *value, UINTN size)
{
    UINTN pos = 0, bytes = 0;
    UINT8 *data = chosen_property(tree, &pos, 0, name, &bytes);
    checkpoint(box, "DarwinBoot ");
    checkpoint(box, name);
    if (!data || bytes != size) {
        checkpoint(box, data ? " kept: length differs\n" : " kept: not in /chosen\n");
        return;
    }
    CopyMem(data, value, size);
    checkpoint(box, " from ESP identity\n");
}
#endif

// FEAT_RNG (ID_AA64ISAR0_EL1.RNDR, bits 63:60). RNDR (S3_3_C2_C4_0) clears NZCV when it returns a number and sets Z
// when it has none.
static BOOLEAN hardware_random(UINT64 *value)
{
    UINT64 features, valid;
    __asm__ volatile("mrs %0, id_aa64isar0_el1" : "=r"(features));
    if (!(features >> 60)) return FALSE;
    __asm__ volatile("mrs %0, s3_3_c2_c4_0\n\tcset %1, ne" : "=r"(*value), "=r"(valid) :: "cc");
    return valid != 0;
}

// /chosen/random-seed is generated once per build, so every copy of BOOT.BIN starts XNU's early random generator
// (PE_get_random_seed) from the same bytes. Mix in this boot's: RNDR where the CPU has it, the counter always.
static void refresh_seed(struct mailbox *box, UINT8 *tree)
{
    UINTN pos = 0, bytes = 0, fresh = 0;
    UINT8 *seed = chosen_property(tree, &pos, 0, "random-seed", &bytes);
    if (!seed) {
        checkpoint(box, "DarwinBoot random-seed missing\n");
        return;
    }
    for (UINTN at = 0; at + 8 <= bytes; at += 8) {
        UINT64 mix = counter(), random;
        if (hardware_random(&random)) {
            mix ^= random;
            ++fresh;
        }
        WriteUnaligned64((UINT64 *)(seed + at), ReadUnaligned64((UINT64 *)(seed + at)) ^ mix);
    }
    checkpoint(box, fresh && fresh == bytes / 8 ? "DarwinBoot random-seed from RNDR\n" :
                    fresh ? "DarwinBoot random-seed partly from RNDR\n" : "DarwinBoot random-seed without RNDR\n");
}

EFI_STATUS EFIAPI DarwinRamEntry(EFI_HANDLE image, EFI_SYSTEM_TABLE *st)
{
    VOID *hob = GetFirstGuidHob(&gSiliciumEntryArgHobGuid);
    if (!hob) system_reset();
    struct handoff *handoff = (VOID *)(UINTN)*(UINT64 *)GET_GUID_HOB_DATA(hob);
    struct mailbox *box = &handoff->console;
    checkpoint(box, "DarwinBoot enter\n");
    panel_reset_checkpoint(handoff);
    const struct boot_bundle *input = handoff->bundle;
#ifdef DARWIN_ESP
    DEVICE_IDENTITY identity;
    identity.Present = FALSE;
#endif
    if (!input) {
#ifdef DARWIN_ESP
        if (EFI_ERROR(UfsLoadEspBundle(box, &input, &identity)))
            failure(box, "ESP bundle unavailable\n");
#else
        failure(box, "Missing embedded Darwin bundle\n");
#endif
    }
    KERNEL kernel;
    if (EFI_ERROR(ParseKernel(input->data, input->kernel_bytes, &kernel)))
        failure(box, "KC parse failed\n");

    EFI_MEMORY_REGION_DESCRIPTOR ram, display;
    if (EFI_ERROR(LocateMemoryRegionByName("XNU_RAM", &ram)) ||
        EFI_ERROR(LocateMemoryRegionByName("Display_Reserved", &display)))
        failure(box, "board map missing\n");
    UINT64 slide_in_block = kernel.Base & (SIZE_2MB - 1);
    UINT64 address = ram.Address + slide_in_block;
    UINT64 kernel_span = kernel.End - kernel.Base;
    UINT64 args_pa = ALIGN_VALUE(address + kernel_span, SIZE_16KB);
    UINT8 *tree = (UINT8 *)(UINTN)(args_pa + EFI_PAGE_SIZE);
    UINT64 seed_pa = ALIGN_VALUE((UINTN)tree + input->tree_bytes, EFI_PAGE_SIZE);
    UINT64 trust_pa = ALIGN_VALUE(seed_pa + input->seed_bytes, EFI_PAGE_SIZE);
    UINT64 top = ALIGN_VALUE(trust_pa + input->trust_bytes, SIZE_16KB);
    if (ram.Address != MAIN_BASE || top < address || top + MAIN_SPAN / 64 < top ||
        top + MAIN_SPAN / 64 > ram.Address + ram.Length) failure(box, "KC window full\n");
    ZeroMem((VOID *)(UINTN)address, top - address);
    for (UINTN i = 0; i < kernel.Count; ++i) {
        SEGMENT *seg = &kernel.Segments[i];
        CopyMem((VOID *)(UINTN)(address + seg->Address - kernel.Base),
                input->data + seg->FileOffset, seg->FileSize);
    }
    checkpoint(box, "DarwinBoot KC loaded\n");

    const UINT8 *adt = input->data + input->kernel_bytes;
    CopyMem(tree, adt, input->tree_bytes);
    UINTN pos = 0, seed = MAX_UINTN, trust = MAX_UINTN, addon = MAX_UINTN, policy = MAX_UINTN;
    UINT64 owned = 0;
    BOOLEAN packed = FALSE;
    if (!AdtNode(tree, input->tree_bytes, &pos, 0, 3, &seed, &trust, &addon,
                 &policy, &owned, &packed) || pos != input->tree_bytes)
        failure(box, "ADT parse failed\n");
    UINT8 *outside = match_chosen(tree, "darwinboot-memory-outside", OutsideInput, sizeof(OutsideInput),
                                  128 * sizeof(struct memory_run));
    if (owned != MAIN_SPAN || !outside ||
        !match_chosen(tree, "darwinboot-dram-banks", DdrBanks, sizeof(DdrBanks), sizeof(DdrBanks)) ||
        !match_chosen(tree, "darwinboot-memory-excluded", MainHoles, sizeof(MainHoles), sizeof(MainHoles)))
        failure(box, "FD and ADT memory maps differ\n");
#ifdef DARWIN_ESP
    // The build carries placeholders; this tablet's values come from the ESP (EspBundle.c). Without the file (a
    // temporary RAM boot, or an installation before it) the placeholders stay.
    if (identity.Present) {
        set_chosen(box, tree, "unique-chip-id", identity.Ecid, sizeof(identity.Ecid));
        set_chosen(box, tree, "mac-address-wifi0", identity.WifiMac, sizeof(identity.WifiMac));
    }
#endif
    refresh_seed(box, tree);
    const UINT8 *seed_data = adt + input->tree_bytes;
    if (input->seed_bytes) {
        if (!packed || seed == MAX_UINTN) failure(box, "ADT missing PackedRAMDisk\n");
        CopyMem((VOID *)(UINTN)seed_pa, seed_data, input->seed_bytes);
        set_range(tree, seed, seed_pa, input->seed_bytes);
    }
    if (input->trust_bytes) {
        if (trust == MAX_UINTN) failure(box, "ADT missing TrustCache\n");
        CopyMem((VOID *)(UINTN)trust_pa, seed_data + input->seed_bytes, input->trust_bytes);
        set_range(tree, trust, trust_pa, input->trust_bytes);
    }
    DARWIN_BOOT_ARGS *args = (VOID *)(UINTN)args_pa;
    args->Revision = 2;
    args->Version = 2;
    args->PhysicalBase = ram.Address;
    args->VirtualBase = kernel.Base - slide_in_block;
    args->MemorySize = MAIN_SPAN;
    args->MemorySizeActual = MAIN_USABLE;
    args->TopOfKernelData = top;
    args->DeviceTree = args->VirtualBase + (UINTN)tree - ram.Address;
    args->DeviceTreeLength = input->tree_bytes;
    CopyMem(args->CommandLine, input->command_line, sizeof(args->CommandLine));
    args->Video[0] = display.Address;
    args->Video[1] = 1;
    args->Video[3] = FixedPcdGet32(PcdFrameBufferWidth);
    args->Video[4] = FixedPcdGet32(PcdFrameBufferHeight);
    args->Video[5] = FixedPcdGet32(PcdFrameBufferColorDepth);
    args->Video[2] = args->Video[3] * args->Video[5] / 8;
    checkpoint(box, "DarwinBoot ADT ready\n");

    EFI_MEMORY_DESCRIPTOR *map = NULL;
    UINTN capacity = 0, size, key, stride;
    checkpoint(box, "DarwinBoot before ExitBootServices\n");
    panel_reset_checkpoint(handoff);
    EFI_STATUS status;
    do {
        status = GetMap(&map, &capacity, &size, &key, &stride);
        if (EFI_ERROR(status)) failure(box, "memory map failed\n");
        status = gBS->ExitBootServices(image, key);
    } while (status == EFI_INVALID_PARAMETER);
    if (EFI_ERROR(status)) failure(box, "ExitBootServices failed\n");
    if (!finalize_outside(outside, map, size, stride)) failure(box, "outside memory map full or invalid\n");
    checkpoint(box, "DarwinBoot XNU entry\n");
    DarwinEnter(args_pa, address + kernel.Entry - kernel.Base, address, top - address,
                args->Video[0], args->Video[2] * args->Video[4]);
    system_reset();
}
