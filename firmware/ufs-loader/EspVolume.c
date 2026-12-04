// SPDX-License-Identifier: BSD-2-Clause-Patent
#include "EspVolume.h"
#include "PianoGpt.h"
#include <Guid/Gpt.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/HobLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/BlockIo.h>
#include <Protocol/DevicePath.h>
#include <Protocol/PartitionInfo.h>
#include <Protocol/SimpleFileSystem.h>
#include "BoardPartition.h"

extern EFI_GUID gSiliciumEntryArgHobGuid;
static EFI_LBA mFirst, mLast;
static EFI_BLOCK_IO_MEDIA mMedia;
static EFI_BLOCK_IO_PROTOCOL mBlock;
// The GPT entry the window was found by, so a consumer can confirm the partition by type and name.
static EFI_PARTITION_INFO_PROTOCOL mPartition;
#pragma pack(1)
static struct {
    VENDOR_DEVICE_PATH Vendor;
    EFI_DEVICE_PATH_PROTOCOL End;
} mPath = {
    { { HARDWARE_DEVICE_PATH, HW_VENDOR_DP, { sizeof(VENDOR_DEVICE_PATH), 0 } },
      { 0x1cd99ec4, 0xdaa0, 0x4467, { 0xa6,0x87,0xb0,0x05,0xf4,0xe4,0xa3,0x31 } } },
    { END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE, { sizeof(EFI_DEVICE_PATH_PROTOCOL), 0 } }
};
#pragma pack()

static EFI_STATUS EFIAPI ReadBlocks(EFI_BLOCK_IO_PROTOCOL *This, UINT32 MediaId, EFI_LBA Lba, UINTN Bytes, VOID *Buffer)
{
    if (This != &mBlock || !Buffer) return EFI_INVALID_PARAMETER;
    if (!mMedia.MediaPresent) return EFI_NO_MEDIA;
    if (MediaId != mMedia.MediaId) return EFI_MEDIA_CHANGED;
    if (Bytes % mMedia.BlockSize) return EFI_BAD_BUFFER_SIZE;
    if (!Bytes) return EFI_SUCCESS;
    UINT64 blocks = Bytes / mMedia.BlockSize;
    if (Lba > mMedia.LastBlock || blocks - 1 > mMedia.LastBlock - Lba) return EFI_INVALID_PARAMETER;
    UINT8 *next = Buffer;
    while (blocks) {
        UINT16 count = (UINT16)MIN(blocks, UFS_DATA_BYTES / mMedia.BlockSize);
        EFI_STATUS status = UfsRead((UINT32)(mFirst + Lba), count, next);
        if (EFI_ERROR(status)) return status;
        blocks -= count;
        Lba += count;
        next += count * mMedia.BlockSize;
    }
    return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI WriteBlocks(EFI_BLOCK_IO_PROTOCOL *This, UINT32 MediaId, EFI_LBA Lba, UINTN Bytes, VOID *Buffer)
{
    return EFI_WRITE_PROTECTED;
}
static EFI_STATUS EFIAPI Flush(EFI_BLOCK_IO_PROTOCOL *This) { return EFI_SUCCESS; }
static EFI_STATUS EFIAPI Reset(EFI_BLOCK_IO_PROTOCOL *This, BOOLEAN Extended) { return EFI_SUCCESS; }

static EFI_STATUS FindEsp(UINT64 Last, UINT32 BlockBytes)
{
    UINT8 *sector = AllocatePool(BlockBytes);
    if (!sector) return EFI_OUT_OF_RESOURCES;
    PIANO_GPT_HEADER header;
    EFI_STATUS status = UfsRead(1, 1, sector);
    if (!EFI_ERROR(status)) status = PianoGptParseHeader(sector, BlockBytes, Last, BlockBytes, &header);
    FreePool(sector);
    if (EFI_ERROR(status)) return status;
    UINTN blocks = (header.ArrayBytes + BlockBytes - 1) / BlockBytes;
    UINT8 *entries = AllocatePool(blocks * BlockBytes);
    if (!entries) return EFI_OUT_OF_RESOURCES;
    status = UfsRead((UINT32)header.EntryLba, (UINT16)blocks, entries);
    UINTN active;
    if (!EFI_ERROR(status)) status = PianoGptCheckEntries(entries, header.ArrayBytes, &header, &active);
    if (!EFI_ERROR(status)) {
        status = EFI_NOT_FOUND;
        STATIC CONST EFI_GUID EspType = EFI_PART_TYPE_EFI_SYSTEM_PART_GUID;
        STATIC CONST CHAR16 wanted[] = UFS_ESP_NAME;
        for (UINTN i = 0; i < header.Entries; ++i) {
            EFI_PARTITION_ENTRY *part = (VOID *)(entries + i * header.EntryBytes);
            if (!CompareGuid(&part->PartitionTypeGUID, &EspType) ||
                CompareMem(part->PartitionName, wanted, sizeof(wanted))) continue;
            if (status == EFI_SUCCESS || part->EndingLBA > MAX_UINT32) {
                status = EFI_COMPROMISED_DATA;
                break;
            }
            mFirst = part->StartingLBA;
            mLast = part->EndingLBA;
            CopyMem(&mPartition.Info.Gpt, part, sizeof(mPartition.Info.Gpt));
            status = EFI_SUCCESS;
        }
    }
    FreePool(entries);
    return status;
}

static EFI_STATUS PublishEsp(UINT32 BlockBytes, EFI_HANDLE *Handle)
{
    mMedia.MediaId = 1;
    mMedia.MediaPresent = TRUE;
    mMedia.LogicalPartition = TRUE;
    mMedia.ReadOnly = TRUE;
    mMedia.BlockSize = BlockBytes;
    mMedia.LastBlock = mLast - mFirst;
    mBlock = (EFI_BLOCK_IO_PROTOCOL){EFI_BLOCK_IO_PROTOCOL_REVISION, &mMedia, Reset, ReadBlocks, WriteBlocks, Flush};
    mPartition.Revision = EFI_PARTITION_INFO_PROTOCOL_REVISION;
    mPartition.Type = PARTITION_TYPE_GPT;
    mPartition.System = 1;
    return gBS->InstallMultipleProtocolInterfaces(Handle, &gEfiBlockIoProtocolGuid, &mBlock,
        &gEfiDevicePathProtocolGuid, &mPath, &gEfiPartitionInfoProtocolGuid, &mPartition, NULL);
}

EFI_STATUS UfsOpenEsp(struct mailbox *box, ESP_VOLUME *volume)
{
    UINT64 last;
    SetMem(volume, sizeof(*volume), 0);
    volume->FsStatus = EFI_NOT_STARTED;
    EFI_STATUS status = UfsStart(box, &last, &volume->BlockBytes);
    volume->Stage = UfsStage();
    if (EFI_ERROR(status)) return status;
    volume->Stage = "GPT";
    checkpoint(box, "UFS GPT\n");
    status = FindEsp(last, volume->BlockBytes);
    if (EFI_ERROR(status)) return status;
    volume->First = mFirst;
    volume->Last = mLast;
    volume->Stage = "ESP window";
    status = PublishEsp(volume->BlockBytes, &volume->Handle);
    if (EFI_ERROR(status)) return status;
    gBS->ConnectController(volume->Handle, NULL, NULL, TRUE);
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs;
    volume->FsStatus = gBS->HandleProtocol(volume->Handle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&fs);
    if (!EFI_ERROR(volume->FsStatus))
        volume->FsStatus = fs->OpenVolume(fs, &volume->Root);
    return EFI_SUCCESS;
}

EFI_STATUS UfsCloseEsp(struct mailbox *box, ESP_VOLUME *volume)
{
    EFI_STATUS status = EFI_SUCCESS;
    if (volume->Root) {
        checkpoint(box, "ESP root closing\n");
        status = volume->Root->Close(volume->Root);
        checkpoint(box, "ESP root closed\n");
    }
    // The read-only FAT volume remains bound until ExitBootServices. Its
    // pre-exit callback skips read-only media. Stop only the hardware we own.
    mMedia.MediaPresent = FALSE;
    EFI_STATUS stopped = UfsStop(box);
    return EFI_ERROR(status) ? status : stopped;
}

VOID UfsRecord(struct mailbox *Box, CONST CHAR8 *Text)
{
    // Repeat both polarities in independent slots; each corresponding bit is a vote.
    // The console ring includes the replicas so Linux can archive them after reset.
    UINT8 record[128] = {0};
    UINT32 crc;
    AsciiSPrint((CHAR8 *)record, sizeof(record)-4, "%a", Text);
    crc = PianoGptCrc32(record, sizeof(record)-4);
    CopyMem(record+sizeof(record)-4, &crc, 4);
    volatile UINT8 *data = (volatile UINT8 *)(UINTN)(Box->base + 12);
    for (UINTN i = 0; i < 17; ++i) {
        UINTN pos = 4096 + 512*i;
        for (UINTN j = 0; j < sizeof(record); ++j) {
            data[pos+j] = record[j];
            data[pos+sizeof(record)+j] = ~record[j];
        }
        for (UINTN j=0; j<2*sizeof(record); j+=32) clean(data+pos+j);
    }
    __asm__ volatile("dsb sy" ::: "memory");
    Box->written = 4096 + 16*512 + 2*sizeof(record);
    checkpoint(Box, Text);
}
