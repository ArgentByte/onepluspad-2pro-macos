// SPDX-License-Identifier: BSD-2-Clause-Patent
#pragma once
#include <IOKit/IOService.h>
#include "BatteryWire.h"
#include "ChargeContract.h"
namespace erhaipower {
bool publish(IOService *owner, const PbmState &battery, const PianoChargeContract &contract, uint64_t now);
void invalidate();
}
