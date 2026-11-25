// SPDX-License-Identifier: BSD-2-Clause-Patent
#pragma once
struct mailbox;
struct boot_bundle;
EFI_STATUS UfsLoadEspBundle(struct mailbox *Box, const struct boot_bundle **Bundle);
