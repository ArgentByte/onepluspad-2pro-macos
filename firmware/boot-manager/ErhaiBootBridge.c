// SPDX-License-Identifier: BSD-2-Clause-Patent
// Board seam for UniXNULib: consume the stage 0 handoff record, record and
// revert pre-OS boot attempt counters in the retained-memory mailbox, write
// one-shot requests, reboot to fastboot, find an embedded Darwin bundle and
// feed the watchdog while the menu waits.
//
// The mailbox page is mapped uncached in the firmware memory map (checked when
// the tree is staged), so plain 32-bit volatile accesses reach DRAM directly.
// Hardware reference: Linux sm8750-erhai.dts, pmk8550.dtsi (nvmem-reboot-mode,
// reboot-reason@48), drivers/spmi/spmi-pmic-arb.c (v7) and
// drivers/watchdog/gunyah_wdt.c.
#include <PiDxe.h>

#include "Internal.h"

#include <Library/ArmSmcLib.h>
#include <Library/HobLib.h>
#include <Library/IoLib.h>
#include <Protocol/PartitionInfo.h>

#include "BootHandoff.h"
#include "Handoff.h"
#include "ErhaiBootBoard.h"
#include "LinuxFdtTransplant.h"

#define DARWIN_PREV_BUNDLE_PATH L"\\EFI\\DARWIN\\BOOT.PREV.BIN"

extern EFI_GUID gSiliciumEntryArgHobGuid;

#define SPMI_APID_MAP_OFFSET  0x2000U
#define SPMI_MAX_APIDS        1024U
#define SPMI_OBSV_STRIDE      0x20U
#define SPMI_CHNL_STRIDE      0x1000U
#define SPMI_REG_CMD          0x00U
#define SPMI_REG_STATUS       0x08U
#define SPMI_REG_WDATA0       0x10U
#define SPMI_REG_RDATA0       0x18U
#define SPMI_OP_EXT_WRITEL    0U
#define SPMI_OP_EXT_READL     1U
#define SPMI_STATUS_DONE      0x01U
#define SPMI_STATUS_ERRORS    0x0EU

// Linux drivers/spmi/spmi-pmic-arb.c pmic_arb_wait_for_done (1000 us ceiling).
#define SPMI_POLL_LIMIT_US    1000U

STATIC BOOLEAN              mHandoffSeen;
STATIC BOOLEAN              mHaveAndroid;
STATIC BOOLEAN              mSavedGuardValid;
STATIC struct stage0_record mSavedGuard;

STATIC struct mailbox *GetEntryMailbox(VOID)
{
    VOID *Hob = GetFirstGuidHob(&gSiliciumEntryArgHobGuid);
    if (Hob == NULL || GET_GUID_HOB_DATA_SIZE(Hob) < sizeof(UINT64)) {
        return NULL;
    }
    return (VOID *)(UINTN)*(UINT64 *)GET_GUID_HOB_DATA(Hob);
}

STATIC struct handoff *GetEntryHandoff(VOID)
{
    struct handoff *Handoff = (struct handoff *)GetEntryMailbox();
    return (Handoff != NULL && Handoff->magic == HANDOFF_MAGIC) ? Handoff : NULL;
}

STATIC VOID MenuCheckpoint(CONST CHAR8 *Message)
{
    struct mailbox *Box = GetEntryMailbox();
    if (Box != NULL && Box->base != 0) {
        checkpoint(Box, Message);
    }
}

BOOLEAN ErhaiHasEmbeddedDarwinBundle(VOID)
{
    struct handoff *Handoff = GetEntryHandoff();
    return HANDOFF_HAS(Handoff, bundle) && Handoff->bundle != NULL;
}

EFI_HANDLE ErhaiFindPartitionByName(CONST CHAR8 *Name)
{
    if (Name == NULL || Name[0] == '\0' || AsciiStrLen(Name) > 35) {
        return NULL;
    }
    EFI_HANDLE *Handles = NULL;
    UINTN Count = 0;
    if (EFI_ERROR(gBS->LocateHandleBuffer(ByProtocol, &gEfiPartitionInfoProtocolGuid, NULL, &Count, &Handles))) {
        return NULL;
    }
    EFI_HANDLE Match = NULL;
    for (UINTN i = 0; i < Count; ++i) {
        EFI_PARTITION_INFO_PROTOCOL *Info = NULL;
        if (EFI_ERROR(gBS->HandleProtocol(Handles[i], &gEfiPartitionInfoProtocolGuid, (VOID **)&Info)) ||
            Info == NULL || Info->Revision < EFI_PARTITION_INFO_PROTOCOL_REVISION || Info->Type != PARTITION_TYPE_GPT) {
            continue;
        }
        UINTN k = 0;
        while (Name[k] != '\0' && k < ARRAY_SIZE(Info->Info.Gpt.PartitionName) &&
               Info->Info.Gpt.PartitionName[k] == (CHAR16)(UINT8)Name[k]) {
            ++k;
        }
        if (Name[k] == '\0' && k < ARRAY_SIZE(Info->Info.Gpt.PartitionName) && Info->Info.Gpt.PartitionName[k] == L'\0') {
            if (Match != NULL) {
                Match = NULL;
                break;
            }
            Match = Handles[i];
        }
    }
    FreePool(Handles);
    return Match;
}

EFI_STATUS ErhaiTransplantLinuxFdt(VOID *Tree)
{
    struct handoff *Handoff = GetEntryHandoff();
    if (!HANDOFF_HAS(Handoff, fdt) || Handoff->fdt == NULL || lfdt_check_header(Handoff->fdt) != 0) {
        MenuCheckpoint("Menu linux FDT missing in handoff\n");
        return EFI_SUCCESS;
    }
    if (linux_fdt_transplant(Handoff->fdt, Tree) != 0) {
        MenuCheckpoint("Menu linux FDT transplant failed\n");
        return EFI_VOLUME_CORRUPTED;
    }
    MenuCheckpoint("Menu linux FDT transplanted\n");
    return EFI_SUCCESS;
}

EFI_STATUS ErhaiLoadEntryArgs(
    EFI_HANDLE Volume, CONST CHAR16 *ArgsFile, CONST CHAR16 *ExtraArgs, CHAR16 **OutOptions)
{
    VOID *Raw = NULL;
    UINTN Size = 0;
    EFI_STATUS Status = UniXNUReadFile(Volume, ArgsFile, &Raw, &Size);
    if (EFI_ERROR(Status)) {
        return Status;
    }
    CHAR8 *Text = Raw;
    UINTN Start = 0;
    while (Start < Size && (Text[Start] == ' ' || Text[Start] == '\t' || Text[Start] == '\r' || Text[Start] == '\n')) {
        ++Start;
    }
    while (Size > Start && (Text[Size - 1] == ' ' || Text[Size - 1] == '\t' || Text[Size - 1] == '\r' ||
                            Text[Size - 1] == '\n' || Text[Size - 1] == '\0')) {
        --Size;
    }
    UINTN BaseLen = Size - Start;
    UINTN ExtraLen = (ExtraArgs != NULL) ? StrLen(ExtraArgs) : 0;
    CHAR16 *Combined = AllocateZeroPool((BaseLen + (BaseLen && ExtraLen ? 1 : 0) + ExtraLen + 1) * sizeof(CHAR16));
    if (Combined == NULL) {
        FreePool(Raw);
        return EFI_OUT_OF_RESOURCES;
    }
    UINTN Out = 0;
    for (UINTN i = 0; i < BaseLen; ++i) {
        UINT8 ch = (UINT8)Text[Start + i];
        Combined[Out++] = (ch >= 0x20U && ch < 0x7FU) ? (CHAR16)ch : L' ';
    }
    FreePool(Raw);
    if (ExtraLen > 0) {
        if (Out > 0) Combined[Out++] = L' ';
        CopyMem(Combined + Out, ExtraArgs, ExtraLen * sizeof(CHAR16));
        Out += ExtraLen;
    }
    Combined[Out] = L'\0';
    *OutOptions = Combined;
    return EFI_SUCCESS;
}

VOID ErhaiMenuWatchdogKick(VOID)
{
    // Gunyah watchdog PING (SMC32 0x86000007, Linux drivers/watchdog/gunyah_wdt.c).
    ARM_SMC_ARGS Args;
    ZeroMem(&Args, sizeof(Args));
    Args.Arg0 = 0x86000007U;
    ArmCallSmc(&Args);
}

VOID ErhaiMenuNoteHealthyExit(VOID)
{
    if (ERHAI_MAILBOX_BASE != 0) {
        (VOID)stage0_guard_clear_launcher((volatile void *)(UINTN)ERHAI_MAILBOX_BASE);
    }
}

VOID ErhaiBeforeStartEntry(CONST CHAR8 *EntryId)
{
    if (ERHAI_MAILBOX_BASE == 0) {
        return;
    }
    volatile void *Mailbox = (volatile void *)(UINTN)ERHAI_MAILBOX_BASE;
    mSavedGuardValid = stage0_guard_read(Mailbox, &mSavedGuard) != 0;
    if (EntryId != NULL && AsciiStrCmp(EntryId, "linux") == 0) {
        (VOID)stage0_guard_note_attempt(Mailbox, STAGE0_ID_LINUX);
    } else {
        (VOID)stage0_guard_clear_launcher(Mailbox);
    }
}

VOID ErhaiAfterEntryReturned(CONST CHAR8 *EntryId)
{
    (VOID)EntryId;
    if (ERHAI_MAILBOX_BASE == 0) {
        return;
    }
    volatile void *Mailbox = (volatile void *)(UINTN)ERHAI_MAILBOX_BASE;
    if (mSavedGuardValid) {
        (VOID)stage0_guard_write(Mailbox, &mSavedGuard);
    } else {
        (VOID)stage0_guard_clear(Mailbox);
    }
}

EFI_STATUS ErhaiBootActionAndroid(VOID)
{
    if (ERHAI_MAILBOX_BASE == 0) {
        MenuCheckpoint("Menu android unavailable: no mailbox\n");
        return EFI_UNSUPPORTED;
    }
    if (mHandoffSeen && !mHaveAndroid) {
        MenuCheckpoint("Menu android unavailable: no Android kernel\n");
        return EFI_NOT_FOUND;
    }
    volatile void *Mailbox = (volatile void *)(UINTN)ERHAI_MAILBOX_BASE;
    // Only stage 0 clears the one-shot request before jumping to Android.
    if (stage0_request_write(Mailbox, STAGE0_ID_ANDROID) != 0) {
        MenuCheckpoint("Menu android failed: mailbox read-back\n");
        return EFI_DEVICE_ERROR;
    }
    (VOID)stage0_guard_clear_launcher(Mailbox);
    MenuCheckpoint("Menu android request written\n");
    // PSCI SYSTEM_RESET, the reset Linux issues for a plain reboot; the mailbox
    // was measured to survive it.
    gRT->ResetSystem(EfiResetCold, EFI_SUCCESS, 0, NULL);
    return EFI_DEVICE_ERROR;
}

STATIC EFI_STATUS WaitSpmiChannel(UINTN ChannelBase)
{
    for (UINTN us = 0; us < SPMI_POLL_LIMIT_US; ++us) {
        UINT32 Status = MmioRead32(ChannelBase + SPMI_REG_STATUS);
        if ((Status & SPMI_STATUS_DONE) != 0) {
            return (Status & SPMI_STATUS_ERRORS) != 0 ? EFI_DEVICE_ERROR : EFI_SUCCESS;
        }
        gBS->Stall(1);
    }
    return EFI_TIMEOUT;
}

STATIC EFI_STATUS FindEe0Apid(UINT16 Ppid, UINT16 *OutApid)
{
    UINT32 Version = MmioRead32(ERHAI_SPMI_CORE);
    UINT32 Count   = MmioRead32(ERHAI_SPMI_CORE + 4U) & 0x7FFU;
    if ((Version >> 28) != 7U || Count == 0 || Count > SPMI_MAX_APIDS) {
        return EFI_UNSUPPORTED;
    }
    for (UINT32 i = 0; i < Count; ++i) {
        UINT32 Map = MmioRead32(ERHAI_SPMI_CORE + SPMI_APID_MAP_OFFSET + 4U * i);
        if (Map == 0 || ((Map >> 8) & 0xFFFU) != Ppid) {
            continue;
        }
        if ((MmioRead32(ERHAI_SPMI_CONFIG + 4U * i) & 0x7U) == 0) {
            *OutApid = (UINT16)i;
            return EFI_SUCCESS;
        }
    }
    return EFI_NOT_FOUND;
}

STATIC EFI_STATUS PmicRead8(UINT16 Apid, UINT8 Offset, UINT8 *Value)
{
    UINTN Obsv = ERHAI_SPMI_OBSERVER + (UINTN)SPMI_OBSV_STRIDE * Apid;
    MmioWrite32(Obsv + SPMI_REG_CMD, (SPMI_OP_EXT_READL << 27) | ((UINT32)Offset << 4));
    EFI_STATUS Status = WaitSpmiChannel(Obsv);
    if (!EFI_ERROR(Status)) {
        *Value = (UINT8)MmioRead32(Obsv + SPMI_REG_RDATA0);
    }
    return Status;
}

STATIC EFI_STATUS PmicWriteVerified8(UINT16 Apid, UINT8 Offset, UINT8 Value)
{
    UINTN Chnl = ERHAI_SPMI_CHANNELS + (UINTN)SPMI_CHNL_STRIDE * Apid;
    MmioWrite32(Chnl + SPMI_REG_WDATA0, Value);
    MmioWrite32(Chnl + SPMI_REG_CMD, (SPMI_OP_EXT_WRITEL << 27) | ((UINT32)Offset << 4));
    EFI_STATUS Status = WaitSpmiChannel(Chnl);
    if (EFI_ERROR(Status)) {
        return Status;
    }
    UINT8 ReadBack = (UINT8)~Value;
    Status = PmicRead8(Apid, Offset, &ReadBack);
    if (EFI_ERROR(Status)) {
        return Status;
    }
    return ReadBack == Value ? EFI_SUCCESS : EFI_DEVICE_ERROR;
}

EFI_STATUS ErhaiBootActionFastboot(VOID)
{
    // The reboot-reason cell Linux nvmem-reboot-mode writes for `reboot bootloader`.
    if (ERHAI_REBOOT_REASON_PPID == 0) {
        MenuCheckpoint("Menu fastboot unavailable: no reboot-reason cell\n");
        return EFI_UNSUPPORTED;
    }
    UINT16 Apid = 0;
    UINT8  Old  = 0;
    EFI_STATUS Status = FindEe0Apid(ERHAI_REBOOT_REASON_PPID, &Apid);
    if (!EFI_ERROR(Status)) {
        Status = PmicRead8(Apid, ERHAI_REBOOT_REASON_OFFSET, &Old);
    }
    if (!EFI_ERROR(Status)) {
        UINT8 Keep = (UINT8)((1U << ERHAI_REBOOT_REASON_SHIFT) - 1U);
        UINT8 Next = (UINT8)((Old & Keep) | (ERHAI_REBOOT_MODE_BOOTLOADER << ERHAI_REBOOT_REASON_SHIFT));
        Status = PmicWriteVerified8(Apid, ERHAI_REBOOT_REASON_OFFSET, Next);
    }
    if (EFI_ERROR(Status)) {
        MenuCheckpoint("Menu fastboot failed: reboot-reason write\n");
        return Status;
    }
    if (ERHAI_MAILBOX_BASE != 0) {
        (VOID)stage0_guard_clear((volatile void *)(UINTN)ERHAI_MAILBOX_BASE);
    }
    MenuCheckpoint("Menu fastboot reason written\n");
    gRT->ResetSystem(EfiResetCold, EFI_SUCCESS, 0, NULL);
    return EFI_DEVICE_ERROR;
}

// Drop entries that cannot work on this installation: without an Android
// kernel in boot_a the request would only come back to this menu.
STATIC VOID DropAndroidEntries(UNIXNU_CONFIG *Config)
{
    UINTN Out = 0;
    UINTN Default = Config->DefaultIndex;
    for (UINTN In = 0; In < Config->EntryCount; ++In) {
        UNIXNU_ENTRY *Entry = &Config->Entries[In];
        if (Entry->Type == UniXNUEntryAction && Entry->Action == UniXNUActionAndroid && Config->EntryCount - (In - Out) > 1) {
            if (In < Config->DefaultIndex) {
                --Default;
            } else if (In == Config->DefaultIndex) {
                Default = 0;
            }
            continue;
        }
        if (Out != In) {
            CopyMem(&Config->Entries[Out], Entry, sizeof(*Entry));
        }
        ++Out;
    }
    Config->EntryCount   = Out;
    Config->DefaultIndex = Default < Out ? Default : 0;
}

STATIC BOOLEAN HasMacosFallbackBundle(CONST UNIXNU_CONFIG *Config)
{
    for (UINTN i = 0; i < Config->EntryCount; ++i) {
        CONST UNIXNU_ENTRY *Entry = &Config->Entries[i];
        if (Entry->Id != NULL && AsciiStrCmp(Entry->Id, "macos") == 0 && Entry->Volume != NULL) {
            return UniXNUFileExists(Entry->Volume, DARWIN_PREV_BUNDLE_PATH);
        }
    }
    return FALSE;
}

VOID ErhaiApplyStage0Handoff(UNIXNU_CONFIG *Config)
{
    if (Config == NULL || Config->EntryCount == 0 || ERHAI_MAILBOX_BASE == 0) {
        return;
    }

    volatile void *Mailbox = (volatile void *)(UINTN)ERHAI_MAILBOX_BASE;
    struct stage0_record Handoff;
    if (stage0_handoff_consume(Mailbox, &Handoff)) {
        mHandoffSeen = TRUE;
        mHaveAndroid = (Handoff.flags & STAGE0_HF_HAVE_ANDROID) != 0;

        CHAR8 Line[144];
        AsciiSPrint(Line, sizeof(Line),
                    "Menu handoff target=%u request=%u keys=%02x flags=%02x mode=%u attempts=%u/%u/%u/%u\n",
                    Handoff.target, Handoff.request_target, Handoff.keys, Handoff.flags, Handoff.boot_mode,
                    Handoff.attempts[0], Handoff.attempts[1], Handoff.attempts[2], Handoff.attempts[3]);
        MenuCheckpoint(Line);

        if (!mHaveAndroid) {
            DropAndroidEntries(Config);
        }
    } else if (stage0_guard_read(Mailbox, &Handoff)) {
        // Temporary RAM boots enter UEFI without Stage 0; still honor active guard counts.
        Handoff.target = STAGE0_ID_NONE;
        Handoff.flags  = 0U;
        Handoff.keys   = 0U;
        MenuCheckpoint("Menu handoff absent; guard record active\n");
    } else {
        MenuCheckpoint("Menu handoff absent\n");
        return;
    }

    BOOLEAN HasPrev = HasMacosFallbackBundle(Config);
    CONST CHAR8 **Ids = AllocateZeroPool(Config->EntryCount * sizeof(CHAR8 *));
    if (Ids == NULL) {
        return;
    }
    for (UINTN i = 0; i < Config->EntryCount; ++i) {
        Ids[i] = Config->Entries[i].Id;
    }
    struct boot_menu_decision Decision = boot_apply_handoff_policy_ex(
        Ids, (unsigned)Config->EntryCount, (unsigned)Config->DefaultIndex,
        (int)Config->Timeout, &Handoff, HasPrev ? 1 : 0);
    FreePool(Ids);

    Config->DefaultIndex = Decision.default_index;
    Config->Timeout      = (INTN)Decision.menu_countdown_sec;
    if (Decision.notice != NULL) {
        AsciiStrCpyS(Config->Notice, sizeof(Config->Notice), Decision.notice);
    }
}
