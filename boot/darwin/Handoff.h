// SPDX-License-Identifier: BSD-2-Clause-Patent
#include "Checkpoint.h"

struct handoff {
    struct mailbox console;  // SEC consumes this common prefix.
    const void *bundle;
    const volatile diag_u32 *panel_gpio;
};

struct boot_bundle {
    diag_u32 kernel_bytes;
    diag_u32 tree_bytes;
    diag_u32 seed_bytes;
    diag_u32 trust_bytes;
    char command_line[1024];
    diag_u8 data[];
};

// TLMM CFG and IN_OUT are adjacent 32-bit registers. Bit 0 of IN_OUT is
// the sampled input, bit 1 the output latch; GPIO output enable is CFG[9].
static inline void panel_reset_checkpoint(struct handoff *handoff)
{
    diag_u32 cfg = handoff->panel_gpio[0];
    diag_u32 io = handoff->panel_gpio[1];
    static char record[] = "GPIO98 cfg=00000000 io=00000000\n";
    static const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < 8; ++i) {
        unsigned shift = (7 - i) * 4;
        record[11 + i] = digits[(cfg >> shift) & 15];
        record[23 + i] = digits[(io >> shift) & 15];
    }
    checkpoint(&handoff->console, record);
}
