// SPDX-License-Identifier: BSD-2-Clause-Patent
#include "EspVolume.h"
#include <Library/HobLib.h>
#include <Library/PrintLib.h>

extern EFI_GUID gSiliciumEntryArgHobGuid;

EFI_STATUS EFIAPI ProbeEntry(EFI_HANDLE Image, EFI_SYSTEM_TABLE *System)
{
    VOID *hob = GetFirstGuidHob(&gSiliciumEntryArgHobGuid);
    if (!hob || GET_GUID_HOB_DATA_SIZE(hob) < sizeof(UINT64)) system_reset();
    struct mailbox *box = (VOID *)(UINTN)*(UINT64 *)GET_GUID_HOB_DATA(hob);
    ESP_VOLUME volume;
    CHAR8 result[124];
    checkpoint(box, "UFS probe enter\n");
    EFI_STATUS status = UfsOpenEsp(box, &volume);
    AsciiSPrint(result, sizeof(result), "UFSESP status=%Lx first=%Lu last=%Lu block=%u fs=%Lx stage=%a\n",
        (UINT64)status, volume.First, volume.Last, volume.BlockBytes, (UINT64)volume.FsStatus, volume.Stage);
    UfsRecord(box, result);
    UfsCloseEsp(box, &volume);
    system_reset();
}
