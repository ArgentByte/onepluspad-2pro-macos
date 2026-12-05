// SPDX-License-Identifier: BSD-2-Clause-Patent
// ErhaiBootMailbox: retained-memory boot mailbox service for macOS at EL1.
//
// Reads board parameters from /chosen/erhai-boot in gIODTPlane:
//   - mailbox-base (u64, required, 4 KiB-aligned physical address)
//   - mailbox-size (u64, optional, default 4096)
//
// Actions via IORegistryEntrySetCFProperties:
//   - "request-next" = "macos" | "linux" | "android" | "menu"
//     (kIOClientPrivilegeAdministrator): writes the Stage 0 one-shot request
//     at +0x00 (magic written last + read-back verified) and clears +0x80.
//   - "clear-attempts" = true (kIOClientPrivilegeAdministrator or "console"
//     for the LoginWindow/Aqua LaunchAgent, matching Nt36536.cpp): clears the
//     +0x80 attempt counters once macOS reaches the login window or desktop.

#include <IOKit/IODeviceMemory.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <libkern/c++/OSBoolean.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSString.h>
#include <libkern/libkern.h>

#include "../../../boot/stage0/handoff.h"

namespace {

unsigned parseTargetName(const char *s)
{
    if (!s) return STAGE0_ID_NONE;
    if (strcasecmp(s, "android") == 0) return STAGE0_ID_ANDROID;
    if (strcasecmp(s, "macos") == 0) return STAGE0_ID_MACOS;
    if (strcasecmp(s, "linux") == 0 || strcasecmp(s, "ubuntu") == 0) return STAGE0_ID_LINUX;
    if (strcasecmp(s, "menu") == 0) return STAGE0_ID_MENU;
    return STAGE0_ID_NONE;
}

bool readDtU64(IORegistryEntry *node, const char *name, uint64_t &out)
{
    auto *data = OSDynamicCast(OSData, node->getProperty(name));
    if (!data || data->getLength() != 8) return false;
    const auto *b = static_cast<const uint8_t *>(data->getBytesNoCopy());
    out = 0;
    for (unsigned i = 0; i < 8; ++i) {
        out |= static_cast<uint64_t>(b[i]) << (i * 8);
    }
    return true;
}

}  // namespace

class ErhaiBootMailbox : public IOService {
    OSDeclareDefaultStructors(ErhaiBootMailbox)

private:
    IOLock        *fLock;
    IOMemoryMap   *fMap;
    volatile void *fMailbox;

public:
    IOService *probe(IOService *provider, SInt32 *score) override;
    bool start(IOService *provider) override;
    void free() override;
    IOReturn setProperties(OSObject *properties) override;
};

OSDefineMetaClassAndStructors(ErhaiBootMailbox, IOService)

IOService *ErhaiBootMailbox::probe(IOService *provider, SInt32 *score)
{
    if (!OSDynamicCast(IOPlatformExpertDevice, provider)) return nullptr;
    IORegistryEntry *node = IORegistryEntry::fromPath("/chosen/erhai-boot", gIODTPlane);
    if (!node) return nullptr;
    node->release();
    return IOService::probe(provider, score);
}

bool ErhaiBootMailbox::start(IOService *provider)
{
    if (!IOService::start(provider)) return false;

    IORegistryEntry *node = IORegistryEntry::fromPath("/chosen/erhai-boot", gIODTPlane);
    if (!node) return false;

    uint64_t base = 0;
    uint64_t size = STAGE0_MAILBOX_BYTES;
    const bool hasBase = readDtU64(node, "mailbox-base", base);
    (void)readDtU64(node, "mailbox-size", size);
    node->release();

    if (!hasBase || base == 0 || (base & 0xFFFULL) != 0 ||
        size < STAGE0_MAILBOX_BYTES || (size & 0xFFFULL) != 0) {
        IOLog("ErhaiBootMailbox: invalid /chosen/erhai-boot mailbox bounds\n");
        return false;
    }

    fLock = IOLockAlloc();
    if (!fLock) return false;

    IODeviceMemory *mem = IODeviceMemory::withRange(base, size);
    fMap = mem ? mem->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
    if (mem) mem->release();
    if (!fMap || !fMap->getVirtualAddress()) {
        OSSafeReleaseNULL(fMap);
        IOLockFree(fLock);
        fLock = nullptr;
        return false;
    }
    fMailbox = reinterpret_cast<volatile void *>(fMap->getVirtualAddress());
    registerService();
    return true;
}

void ErhaiBootMailbox::free()
{
    OSSafeReleaseNULL(fMap);
    fMailbox = nullptr;
    if (fLock) {
        IOLockFree(fLock);
        fLock = nullptr;
    }
    IOService::free();
}

IOReturn ErhaiBootMailbox::setProperties(OSObject *properties)
{
    OSDictionary *dict = OSDynamicCast(OSDictionary, properties);
    if (!dict || dict->getCount() != 1) return kIOReturnBadArgument;
    if (!fLock || !fMailbox) return kIOReturnNotReady;

    const bool isAdmin =
        IOUserClient::clientHasPrivilege(current_task(), kIOClientPrivilegeAdministrator) == kIOReturnSuccess;

    if (OSObject *reqObj = dict->getObject("request-next")) {
        if (!isAdmin) return kIOReturnNotPrivileged;
        auto *str = OSDynamicCast(OSString, reqObj);
        const unsigned target = str ? parseTargetName(str->getCStringNoCopy()) : STAGE0_ID_NONE;
        if (!stage0_id_is_request_target(target)) return kIOReturnBadArgument;

        IOLockLock(fLock);
        const int wrote = stage0_request_write(fMailbox, target);
        if (wrote == 0) (void)stage0_guard_clear(fMailbox);
        IOLockUnlock(fLock);
        return wrote == 0 ? kIOReturnSuccess : kIOReturnIOError;
    }

    if (OSObject *clearObj = dict->getObject("clear-attempts")) {
        if (!isAdmin && IOUserClient::clientHasPrivilege(current_task(), "console") != kIOReturnSuccess) {
            return kIOReturnNotPrivileged;
        }
        auto *b = OSDynamicCast(OSBoolean, clearObj);
        if (!b || !b->isTrue()) return kIOReturnBadArgument;

        IOLockLock(fLock);
        const int rc = stage0_guard_clear(fMailbox);
        IOLockUnlock(fLock);
        if (rc == 0) {
            IOLog("ErhaiBootMailbox: clear-attempts ok\n");
            return kIOReturnSuccess;
        }
        return kIOReturnIOError;
    }

    return kIOReturnUnsupported;
}
