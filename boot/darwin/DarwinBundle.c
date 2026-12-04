// SPDX-License-Identifier: BSD-2-Clause-Patent
// Reads the DarwinBoot bundle and this tablet's identity from a FAT volume.
#include "DarwinBundle.h"
#include "Handoff.h"
#include <Library/ArmSmcLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/SimpleFileSystem.h>

EFI_STATUS DarwinPingWatchdog(VOID)
{
    // Gunyah watchdog PING, the same SMC32 function used by the arm64 entry.
    ARM_SMC_ARGS args = {0};
    args.Arg0 = 0x86000007U;
    ArmCallSmc(&args);
    return (UINT32)args.Arg0 == 0 ? EFI_SUCCESS : EFI_DEVICE_ERROR;
}

static VOID FileMark(struct mailbox *box, const CHAR8 *name, UINT64 value)
{
    CHAR8 line[92];
    AsciiSPrint(line,sizeof(line),"ESP %a=%Lx ticks=%Lu\n",name,value,counter()-box->armed_at);
    checkpoint(box,line);
}

// EFI/DARWIN/IDENTITY.BIN, written by the host installer (tools/installer/identity.py); 32 bytes:
//    0  magic "DRID"
//    4  version, u16 little-endian: 1
//    6  zero (2 bytes)
//    8  ECID: the property bytes of /chosen/unique-chip-id (a little-endian u64), not all zero
//   16  Wi-Fi MAC, first byte first: unicast, not all zero
//   22  zero (6 bytes)
//   28  CRC-32 (IEEE 802.3) of bytes 0-27, u32 little-endian
// The values identify this tablet: the checkpoints say whether the file was used, never what it holds.
static const CHAR8 *IdentityProblem(CONST UINT8 *Data, UINTN Bytes)
{
    if (Bytes != 32) return "size";
    if (CompareMem(Data, "DRID", 4) || Data[4] != 1 || Data[5]) return "format";
    UINT32 crc = Data[28] | (UINT32)Data[29] << 8 | (UINT32)Data[30] << 16 | (UINT32)Data[31] << 24;
    UINT32 sum;
    if (EFI_ERROR(gBS->CalculateCrc32((VOID *)Data, 28, &sum)) || sum != crc) return "checksum";
    if (IsZeroBuffer(Data + 8, 8)) return "ECID";
    if ((Data[16] & 1) || IsZeroBuffer(Data + 16, 6)) return "MAC";
    return NULL;
}

static VOID ReadIdentity(struct mailbox *box, EFI_FILE_PROTOCOL *root, DEVICE_IDENTITY *identity)
{
    EFI_FILE_PROTOCOL *file;
    UINT8 data[33];
    UINTN read = sizeof(data);
    CHAR8 line[64];
    EFI_STATUS status = root->Open(root, &file, L"\\EFI\\DARWIN\\IDENTITY.BIN", EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(status)) {
        AsciiSPrint(line, sizeof(line), "ESP identity absent status=%Lx\n", (UINT64)status);
        checkpoint(box, line);
        return;
    }
    status = file->Read(file, &read, data);
    file->Close(file);
    const CHAR8 *problem = EFI_ERROR(status) ? "read" : IdentityProblem(data, read);
    if (problem) {
        AsciiSPrint(line, sizeof(line), "ESP identity ignored: %a\n", problem);
        checkpoint(box, line);
        return;
    }
    CopyMem(identity->Ecid, data + 8, sizeof(identity->Ecid));
    CopyMem(identity->WifiMac, data + 16, sizeof(identity->WifiMac));
    identity->Present = TRUE;
    checkpoint(box, "ESP identity loaded\n");
}

static EFI_STATUS ReadBundle(struct mailbox *box, EFI_FILE_PROTOCOL *file, const struct boot_bundle **out, UINTN *outPages)
{
    UINT64 fileSize;
    EFI_STATUS status = file->SetPosition(file, MAX_UINT64);
    if (!EFI_ERROR(status)) status = file->GetPosition(file, &fileSize);
    if (!EFI_ERROR(status)) status = file->SetPosition(file, 0);
    if (EFI_ERROR(status)) return status;
    FileMark(box,"size",fileSize);
    struct boot_bundle header;
    if (fileSize < sizeof(header) || fileSize > MAX_UINTN - EFI_PAGE_MASK) return EFI_BAD_BUFFER_SIZE;
    UINTN read = sizeof(header);
    status = file->Read(file, &read, &header);
    if (EFI_ERROR(status)) return status;
    if (read != sizeof(header)) return EFI_END_OF_FILE;
    FileMark(box,"header",read);
    // Each length is u32; widening before addition covers their full sum.
    UINT64 wanted = (UINT64)sizeof(header) + header.kernel_bytes + header.tree_bytes +
                    header.seed_bytes + header.trust_bytes;
    if (wanted != fileSize || !header.kernel_bytes || !header.tree_bytes ||
        !ScanMem8(header.command_line, sizeof(header.command_line), 0))
        return EFI_COMPROMISED_DATA;
    UINTN pages = EFI_SIZE_TO_PAGES((UINTN)fileSize);
    FileMark(box,"pages",pages);
    struct boot_bundle *buffer = AllocatePages(pages);
    FileMark(box,"allocation",(UINTN)buffer);
    if (!buffer) return EFI_OUT_OF_RESOURCES;
    CopyMem(buffer, &header, sizeof(header));
    UINTN pos = sizeof(header);
    UINT64 pingAt = counter(), interval = frequency() * 10;
    UINTN nextMark = 0;
    while (pos < fileSize) {
        // Complete bounded reads before feeding the 30 s bark / 32 s bite.
        // A stalled request cannot prolong the firmware watchdog.
        UINTN count = MIN((UINTN)fileSize - pos, (UINTN)SIZE_1MB);
        read = count;
        status = file->Read(file, &read, (UINT8 *)buffer + pos);
        if (!EFI_ERROR(status) && read != count) status = EFI_END_OF_FILE;
        if (EFI_ERROR(status)) break;
        pos += read;
        if (pos >= nextMark || pos == fileSize) {
            FileMark(box,"read",pos);
            nextMark = ((pos / SIZE_32MB) + 1) * SIZE_32MB;
        }
        if (counter() - pingAt >= interval) {
            status = DarwinPingWatchdog();
            if (EFI_ERROR(status)) break;
            pingAt = counter();
        }
    }
    if (EFI_ERROR(status)) {
        FreePages(buffer, pages);
    } else {
        *out = buffer;
        if (outPages) *outPages = pages;
    }
    return status;
}

EFI_STATUS DarwinReadBundle(
    struct mailbox *box,
    EFI_HANDLE volumeHandle,
    CONST CHAR16 *bundlePath,
    const struct boot_bundle **out,
    UINTN *outPages,
    DEVICE_IDENTITY *identity)
{
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = NULL;
    EFI_FILE_PROTOCOL *root = NULL;
    EFI_FILE_PROTOCOL *file = NULL;
    CONST CHAR16 *path = (bundlePath && bundlePath[0]) ? bundlePath : L"\\EFI\\DARWIN\\BOOT.BIN";

    *out = NULL;
    if (outPages) *outPages = 0;
    identity->Present = FALSE;
    if (!volumeHandle) return EFI_NOT_FOUND;

    EFI_STATUS status = gBS->HandleProtocol(volumeHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&fs);
    if (!EFI_ERROR(status)) status = fs->OpenVolume(fs, &root);
    if (EFI_ERROR(status)) return status;

    ReadIdentity(box, root, identity);
    status = root->Open(root, &file, (CHAR16 *)path, EFI_FILE_MODE_READ, 0);
    if (!EFI_ERROR(status)) {
        checkpoint(box, "ESP file open\n");
        status = DarwinPingWatchdog();
        FileMark(box, "first ping", status);
        if (!EFI_ERROR(status)) status = ReadBundle(box, file, out, outPages);
        FileMark(box, "reader returned", status);
        EFI_STATUS closed = file->Close(file);
        FileMark(box, "file closed", closed);
        if (!EFI_ERROR(status)) status = closed;
    }
    root->Close(root);
    return status;
}
