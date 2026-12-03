/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Origin: slwyts <slwyts@foxmail.com>, Project-SunUEFI e195e1c7f11a2beb89648abf5c74b72d9071a66d,
 * uefi/handoff/bootselect/Entry.S. Adapted for the Erhai retained-memory request and two direct branches.
 * Placement is data, not code: the composer writes the parameter block below, so one
 * build serves every Linux Image size without relinking. */
.section .text.entry,"ax",%progbits
.global _start
.type _start,%function
_start:
    mov x22, x0
    mov x23, x1
    mov x24, x2
    mov x25, x3
    mov x26, sp
    mrs x27, daif
    msr daifset, #15
    adr x9, __stack_end
    mov sp, x9
    bl selector_consume
    adr x19, _start
    cbnz w0, .Lmac
    ldr x9, selector_image_offset
    sub x19, x19, x9
    ldr w8, selector_linux_code1
    sbfx x8, x8, #0, #26
    add x4, x19, #4
    add x4, x4, x8, lsl #2
    b .Lrestore
.Lmac:
    ldr x9, selector_mac_delta
    add x4, x19, x9
.Lrestore:
    mov sp, x26
    mov x0, x22
    mov x1, x23
    mov x2, x24
    mov x3, x25
    msr daif, x27
    isb
    br x4
.size _start, .-_start

/* Written by the composer (boot/select/compose-coexist). Offsets are from the start of the
 * selector, except image_offset, the selector's offset in the arm64 Image. linux_code1 and
 * linux_bytes are the first branch and the file length of the Linux Image it was placed behind. */
    .balign 8
.global selector_params
selector_params:
    .ascii "ERHSEL01"
selector_stack_end:
    .quad __stack_end
selector_image_offset:
    .quad 0
selector_mac_delta:
    .quad 0
selector_linux_code1:
    .word 0
selector_linux_bytes:
    .word 0

/* Clean and invalidate the range before verifying the consumed request from memory. */
.global selector_flush
.type selector_flush,%function
selector_flush:
    mrs x9, ctr_el0
    ubfx x10, x9, #16, #4
    mov x11, #4
    lsl x11, x11, x10
    sub x10, x11, #1
    bic x10, x0, x10
    add x12, x0, x1
1:  dc civac, x10
    add x10, x10, x11
    cmp x10, x12
    b.lo 1b
    dsb sy
    ret
.size selector_flush, .-selector_flush
.section .note.GNU-stack,"",%progbits
