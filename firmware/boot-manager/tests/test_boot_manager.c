// SPDX-License-Identifier: BSD-2-Clause-Patent
// Host tests for the menu policy (BootHandoff.h), the button state machine
// (ButtonsLogic.h) and, when UNIXNU_TOML_SRC names upstream UniXNUPkg's Toml.c,
// that the generated unixnu.toml samples parse with the firmware's parser.
// The mailbox record format itself is tested with stage 0 (tests/boot).
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../BootHandoff.h"
#include "../ButtonsLogic.h"

#ifdef UNIXNU_TOML_SRC
#include <stdarg.h>
#include <stddef.h>
typedef void      VOID;
typedef char      CHAR8;
typedef uint16_t  CHAR16;
typedef uint8_t   UINT8;
typedef uint32_t  UINT32;
typedef uint64_t  UINT64;
typedef int64_t   INT64;
typedef size_t    UINTN;
typedef ptrdiff_t INTN;
typedef uint8_t   BOOLEAN;
typedef uint64_t  EFI_STATUS;
#define TRUE  ((BOOLEAN)1)
#define FALSE ((BOOLEAN)0)
#define IN
#define OUT
#define OPTIONAL
#define CONST const
#define STATIC static
#define EFIAPI
#define EFI_SUCCESS           0ULL
#define EFI_INVALID_PARAMETER 0x8000000000000002ULL
#define EFI_OUT_OF_RESOURCES  0x8000000000000009ULL
#define EFI_COMPROMISED_DATA  0x8000000000000021ULL
#define EFI_ERROR(s)          (((s) & 0x8000000000000000ULL) != 0)

static inline void *AllocatePool(UINTN n) { return malloc(n ? n : 1); }
static inline void *AllocateZeroPool(UINTN n) { return calloc(1, n ? n : 1); }
static inline void *ReallocatePool(UINTN old_n, UINTN new_n, void *old_p)
{
    void *p = calloc(1, new_n ? new_n : 1);
    if (p && old_p && old_n) {
        memcpy(p, old_p, old_n < new_n ? old_n : new_n);
    }
    free(old_p);
    return p;
}
static inline void FreePool(void *p) { free(p); }
static inline void *CopyMem(void *d, const void *s, UINTN n) { return memcpy(d, s, n); }
static inline void *ZeroMem(void *d, UINTN n) { return memset(d, 0, n); }
static inline INTN AsciiStrCmp(const char *a, const char *b) { return strcmp(a, b); }
static inline INTN AsciiStrnCmp(const char *a, const char *b, UINTN n) { return strncmp(a, b, n); }
static inline UINTN AsciiSPrint(char *out, UINTN sz, const char *fmt, ...)
{
    (void)fmt;
    va_list ap;
    va_start(ap, fmt);
    unsigned line = va_arg(ap, unsigned);
    const char *msg = va_arg(ap, const char *);
    va_end(ap);
    int r = snprintf(out, sz, "line %u: %s", line, msg ? msg : "");
    return r > 0 ? (UINTN)r : 0;
}

typedef enum {
    TomlString,
    TomlInteger,
    TomlBoolean,
    TomlArray,
    TomlTable
} TOML_TYPE;

typedef struct TOML_NODE TOML_NODE;
struct TOML_NODE {
    TOML_TYPE  Type;
    CHAR8     *Key;
    UINTN      Line;
    CHAR8     *String;
    INT64      Integer;
    BOOLEAN    Boolean;
    BOOLEAN    Defined;
    BOOLEAN    TableArray;
    TOML_NODE *Child;
    TOML_NODE *LastChild;
    TOML_NODE *Next;
};

#define UNIXNU_INTERNAL_H_
#include UNIXNU_TOML_SRC
#endif

static void test_handoff_menu_policy(void)
{
    const char *triple_ids[] = { "macos", "linux", "android", "reset", "shutdown", "fastboot" };
    const char *single_ids[] = { "macos", "reset", "shutdown", "fastboot" };

    /* Absent handoff keeps unixnu.toml's default and countdown. */
    struct boot_menu_decision d = boot_apply_handoff_policy(triple_ids, 6, 0, 3, NULL);
    assert(d.default_index == 0 && d.menu_countdown_sec == 3 && d.notice == NULL);

    /* One-shot Linux selects index 1 and boots immediately without countdown. */
    struct stage0_record h;
    memset(&h, 0, sizeof(h));
    h.target = STAGE0_ID_LINUX;
    d = boot_apply_handoff_policy(triple_ids, 6, 0, 3, &h);
    assert(d.default_index == 1 && d.menu_countdown_sec == 0 && d.notice == NULL);

    /* One-shot Linux on a macOS-only layout pauses at the menu with an explanation. */
    d = boot_apply_handoff_policy(single_ids, 4, 0, 0, &h);
    assert(d.default_index == 0 && d.menu_countdown_sec == -1 && d.notice != NULL);

    /* Volume key held at boot forces the menu even on a single-OS (timeout=0) layout. */
    memset(&h, 0, sizeof(h));
    h.target = STAGE0_ID_NONE;
    h.keys   = STAGE0_KEY_VOL_DOWN;
    d = boot_apply_handoff_policy(single_ids, 4, 0, 0, &h);
    assert(d.default_index == 0 && d.menu_countdown_sec == -1 && d.notice == NULL);

    /* Explicit STAGE0_ID_MENU request forces the menu on Mac-style timeout=0 multi-OS. */
    memset(&h, 0, sizeof(h));
    h.target = STAGE0_ID_MENU;
    d = boot_apply_handoff_policy(triple_ids, 6, 2, 0, &h);
    assert(d.default_index == 2 && d.menu_countdown_sec == -1 && d.notice == NULL);

    /* A request that stage 0 could not clear pauses at the menu with an explanation. */
    memset(&h, 0, sizeof(h));
    h.flags = STAGE0_HF_REQ_CLEAR_ERR;
    d = boot_apply_handoff_policy(single_ids, 4, 0, 0, &h);
    assert(d.default_index == 0 && d.menu_countdown_sec == -1 && d.notice != NULL);

    /* Two consecutive unconfirmed boot attempts pause automatic boot for that OS,
     * while an unaffected OS can still boot normally. */
    memset(&h, 0, sizeof(h));
    h.target                      = STAGE0_ID_MACOS;
    h.attempts[STAGE0_ID_MACOS]   = 2U;
    d = boot_apply_handoff_policy(triple_ids, 6, 0, 0, &h);
    assert(d.default_index == 0 && d.menu_countdown_sec == -1 && d.notice != NULL);

    h.target = STAGE0_ID_LINUX;
    d = boot_apply_handoff_policy(triple_ids, 6, 0, 3, &h);
    assert(d.default_index == 1 && d.menu_countdown_sec == 0 && d.notice == NULL);
}

static void test_erhai_buttons_logic(void)
{
    /* boards/erhai/board.toml [input]: KPDPWR 0x80, RESIN (vol_up) 0x40, GPIO6 (vol_down, active-low) 0x01. */
    const struct erhai_btn_board erhai = { 0x80U, 0x40U, 0x00U, 0x01U, 0x00U };

    assert(erhai_buttons_decode(0x00U, 0x01U, &erhai) == 0U);
    assert(erhai_buttons_decode(0x80U, 0x01U, &erhai) == ERHAI_BTN_POWER);
    assert(erhai_buttons_decode(0x40U, 0x01U, &erhai) == ERHAI_BTN_VOL_UP);
    assert(erhai_buttons_decode(0x00U, 0x00U, &erhai) == ERHAI_BTN_VOL_DOWN);
    assert(erhai_buttons_decode(0xC0U, 0x00U, &erhai) == (ERHAI_BTN_POWER | ERHAI_BTN_VOL_UP | ERHAI_BTN_VOL_DOWN));

    /* Power and Volume Up held from Stage 0 into UEFI must not fire spurious Up or Enter. */
    struct erhai_btn_state st;
    erhai_buttons_init(&st, ERHAI_BTN_POWER | ERHAI_BTN_VOL_UP);
    assert(erhai_buttons_step(&st, ERHAI_BTN_POWER | ERHAI_BTN_VOL_UP) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, 0U) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, 0U) == ERHAI_BTN_EVENT_NONE);

    /* Single noisy bounce does not fire; 2 consecutive matching samples emit Up / Down. */
    assert(erhai_buttons_step(&st, ERHAI_BTN_VOL_UP) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, 0U) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, ERHAI_BTN_VOL_UP) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, ERHAI_BTN_VOL_UP) == ERHAI_BTN_EVENT_UP);
    assert(erhai_buttons_step(&st, 0U) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, 0U) == ERHAI_BTN_EVENT_NONE);

    assert(erhai_buttons_step(&st, ERHAI_BTN_VOL_DOWN) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, ERHAI_BTN_VOL_DOWN) == ERHAI_BTN_EVENT_DOWN);
    assert(erhai_buttons_step(&st, 0U) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, 0U) == ERHAI_BTN_EVENT_NONE);

    /* Short power tap (< 50 polls) emits Enter on release. */
    assert(erhai_buttons_step(&st, ERHAI_BTN_POWER) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, ERHAI_BTN_POWER) == ERHAI_BTN_EVENT_NONE);
    for (int i = 0; i < 5; ++i) {
        assert(erhai_buttons_step(&st, ERHAI_BTN_POWER) == ERHAI_BTN_EVENT_NONE);
    }
    assert(erhai_buttons_step(&st, 0U) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, 0U) == ERHAI_BTN_EVENT_ENTER);

    /* Long power hold (>= 50 polls, hardware reset) must not emit Enter on release. */
    assert(erhai_buttons_step(&st, ERHAI_BTN_POWER) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, ERHAI_BTN_POWER) == ERHAI_BTN_EVENT_NONE);
    for (unsigned i = 0; i < ERHAI_BTN_POWER_HOLD_TICKS + 2U; ++i) {
        assert(erhai_buttons_step(&st, ERHAI_BTN_POWER) == ERHAI_BTN_EVENT_NONE);
    }
    assert(erhai_buttons_step(&st, 0U) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, 0U) == ERHAI_BTN_EVENT_NONE);

    /* Volume Up + Volume Down chord emits Escape once and suppresses staggered release. */
    assert(erhai_buttons_step(&st, ERHAI_BTN_VOL_BOTH) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, ERHAI_BTN_VOL_BOTH) == ERHAI_BTN_EVENT_ESC);
    assert(erhai_buttons_step(&st, ERHAI_BTN_VOL_UP) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, ERHAI_BTN_VOL_UP) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, 0U) == ERHAI_BTN_EVENT_NONE);
    assert(erhai_buttons_step(&st, 0U) == ERHAI_BTN_EVENT_NONE);
}

#ifdef UNIXNU_TOML_SRC
static void verify_toml_file(const char *path, const char *expected_default, int64_t expected_timeout, size_t expected_entries)
{
    FILE *fp = fopen(path, "rb");
    assert(fp != NULL);
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    assert(sz > 0);
    fseek(fp, 0, SEEK_SET);
    char *buf = malloc((size_t)sz + 1);
    assert(buf != NULL);
    assert(fread(buf, 1, (size_t)sz, fp) == (size_t)sz);
    buf[sz] = '\0';
    fclose(fp);

    TOML_NODE *root = NULL;
    char err[160] = {0};
    EFI_STATUS st = TomlParse(buf, (UINTN)sz, &root, err, sizeof(err));
    assert(!EFI_ERROR(st) && root != NULL && err[0] == '\0');
    assert(TomlGetInteger(root, "version", 0) == 1);

    TOML_NODE *boot = TomlGet(root, "boot");
    assert(boot != NULL);
    const char *def = TomlGetString(boot, "default", "");
    assert(strcmp(def, expected_default) == 0);
    assert(TomlGetInteger(boot, "timeout", -99) == expected_timeout);

    TOML_NODE *entries = TomlGet(root, "entry");
    assert(entries != NULL && TomlCount(entries) == expected_entries);

    TomlFree(root);
    free(buf);
}
#endif

int main(int argc, char **argv)
{
    test_handoff_menu_policy();
    test_erhai_buttons_logic();

#ifdef UNIXNU_TOML_SRC
    if (argc == 5) {
        verify_toml_file(argv[1], "macos", 0, 4);
        verify_toml_file(argv[2], "macos", 3, 5);
        verify_toml_file(argv[3], "macos", 3, 5);
        verify_toml_file(argv[4], "macos", 3, 6);
    }
#else
    (void)argc;
    (void)argv;
#endif
    return 0;
}
