/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/*
 * Boot menu policy over the stage 0 handoff record (boot/stage0/handoff.h).
 *
 * Freestanding C11 / C++17 with no headers beyond stage0/handoff.h, so the
 * firmware and the host tests compile the same logic.
 */
#ifndef ERHAI_BOOT_HANDOFF_H
#define ERHAI_BOOT_HANDOFF_H

#if defined(__has_include)
#  if __has_include("../../boot/stage0/handoff.h")
#    include "../../boot/stage0/handoff.h"
#  else
#    include "stage0_handoff.h"
#  endif
#else
#  include "stage0_handoff.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* An entry that failed this many times in a row is not started automatically (BM3: stop after two). */
#define BOOT_GUARD_PAUSE_ATTEMPTS    2U

/* Result of applying the handoff record to the loaded menu configuration. */
struct boot_menu_decision {
    unsigned    default_index;
    int         menu_countdown_sec; /* <0 waits in the menu, 0 boots at once, >0 counts down */
    const char *notice;             /* NULL if none */
};

static inline int bh_str_eq(const char *a, const char *b)
{
    if (!a || !b) {
        return 0;
    }
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

/* Consecutive unconfirmed attempts of `entry_id` ([0]=BOOT.BIN, [1]=Android, [2]=macOS, [3]=Linux). */
static inline unsigned boot_entry_attempts(const char *entry_id, const struct stage0_record *handoff)
{
    if (!entry_id || !handoff) {
        return 0U;
    }
    if (bh_str_eq(entry_id, "macos")) {
        stage0_u32 m = handoff->attempts[STAGE0_ID_MACOS];
        stage0_u32 b = handoff->attempts[0];
        return (unsigned)(m >= b ? m : b);
    }
    if (bh_str_eq(entry_id, "linux")) {
        return (unsigned)handoff->attempts[STAGE0_ID_LINUX];
    }
    if (bh_str_eq(entry_id, "android")) {
        return (unsigned)handoff->attempts[STAGE0_ID_ANDROID];
    }
    return 0U;
}

static inline const char *boot_target_id(stage0_u32 target)
{
    switch (target) {
    case STAGE0_ID_MACOS:
        return "macos";
    case STAGE0_ID_LINUX:
        return "linux";
    case STAGE0_ID_ANDROID:
        return "android";
    default:
        return (const char *)0;
    }
}

/*
 * Map (entries, configured default and countdown, a valid handoff record) to
 * the effective default, countdown and notice. A request for a system boots it
 * at once; a held volume key or a menu request shows the menu without a
 * countdown; an entry that failed twice is never started automatically.
 */
static inline struct boot_menu_decision boot_apply_handoff_policy(
    const char *const *entry_ids,
    unsigned entry_count,
    unsigned current_default,
    int current_countdown_sec,
    const struct stage0_record *handoff)
{
    struct boot_menu_decision d;
    d.default_index      = (entry_count > 0U && current_default < entry_count) ? current_default : 0U;
    d.menu_countdown_sec = current_countdown_sec;
    d.notice             = (const char *)0;

    if (!handoff) {
        return d;
    }

    int clear_err  = (handoff->flags & STAGE0_HF_REQ_CLEAR_ERR) != 0U;
    int force_menu = handoff->target == STAGE0_ID_MENU ||
                     (handoff->keys & STAGE0_KEY_VOL_MASK) != 0U ||
                     (handoff->flags & STAGE0_HF_FORCE_MENU) != 0U;

    if (clear_err) {
        d.menu_countdown_sec = -1;
        d.notice             = "One-shot request could not be cleared";
    }

    const char *wanted = boot_target_id(handoff->target);
    if (wanted) {
        unsigned found = entry_count;
        for (unsigned i = 0U; i < entry_count; ++i) {
            if (bh_str_eq(entry_ids[i], wanted)) {
                found = i;
                break;
            }
        }
        if (found < entry_count) {
            d.default_index      = found;
            d.menu_countdown_sec = (force_menu || clear_err) ? -1 : 0;
        } else {
            d.menu_countdown_sec = -1;
            d.notice             = "Requested system is not installed";
        }
    } else if (force_menu) {
        d.menu_countdown_sec = -1;
    }

    if (entry_count > 0U &&
        boot_entry_attempts(entry_ids[d.default_index], handoff) >= BOOT_GUARD_PAUSE_ATTEMPTS) {
        d.menu_countdown_sec = -1;
        d.notice             = "Boot failed twice in a row; automatic boot paused";
    }

    return d;
}

#ifdef __cplusplus
}
#endif

#endif /* ERHAI_BOOT_HANDOFF_H */
