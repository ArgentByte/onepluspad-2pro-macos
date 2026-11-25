/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Origin: Project-SunUEFI e195e1c7f11a2beb89648abf5c74b72d9071a66d, uefi/handoff/bootselect/BootSelect.ld. */
ENTRY(_start)
SECTIONS {
    . = 0;
    .text : { KEEP(*(.text.entry)) *(.text*) }
    .rodata : ALIGN(16) { *(.rodata*) }
    .data : ALIGN(16) { *(.data*) }
    .bss (NOLOAD) : ALIGN(16) { *(.bss*) *(COMMON) }
    .stack (NOLOAD) : ALIGN(16) { . += 8192; __stack_end = .; }
    __mac_entry = ALIGN(SELECTOR_IMAGE_OFFSET + ., 0x200000) - SELECTOR_IMAGE_OFFSET;
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
