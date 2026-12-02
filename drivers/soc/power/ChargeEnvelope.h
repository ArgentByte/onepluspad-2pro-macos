// SPDX-License-Identifier: GPL-2.0-only
// Origin: yzddmr6/linux-sm8750@923afcd8b90b809a1a2925408b03434fe92df3ce
// drivers/power/supply/erhai_cell_envelope.h and erhai_charge_curve.h
// (erhai_curve_select, erhai_curve_start, erhai_cell_cv, erhai_cell_entry).
// Cell data: OnePlusOSS sm8750 cc463675855a, oplus-chg-erhai-common.dtsi
// svooc_charge_strategy (project 24926 includes oplus-chg-24924.dtsi).
// soc_range upper bounds are inclusive, temp_range bounds exclusive; above
// the last SOC boundary the last curve applies until the physical CV.
// Temperatures are in 0.1 C, currents are bus mA before adapter limits.
#pragma once
#include <stdint.h>

namespace erhaipower::envelope {
struct Step { uint16_t mv, ma; bool last; };
struct Curve { const Step *steps; uint8_t count; };
#define ERHAI_CURVE(rows) { rows, uint8_t(sizeof(rows) / sizeof(rows[0])) }

static const Step little_cold_soc20[] = {
    {4150, 3800, 0}, {4150, 3500, 0}, {4150, 3000, 0}, {4510, 2600, 0},
    {4510, 2500, 0}, {4510, 2000, 0}, {4510, 1500, 0}, {4520, 1000, 1},
};
static const Step cool_soc20[] = {
    {4150, 4800, 0}, {4150, 4500, 0}, {4150, 4000, 0}, {4150, 3500, 0}, {4150, 3000, 0},
    {4200, 2900, 0}, {4535, 2500, 0}, {4535, 2000, 0}, {4535, 1500, 0}, {4545, 1000, 1},
};
static const Step little_cool_high_soc20[] = {
    {4230, 6100, 0}, {4230, 5000, 0}, {4230, 4000, 0}, {4380, 3900, 0}, {4380, 3500, 0},
    {4380, 3000, 0}, {4535, 2900, 0}, {4535, 2500, 0}, {4535, 2000, 0}, {4535, 1500, 0},
    {4545, 1000, 1},
};
static const Step normal_high_soc20[] = {
    {4200, 6100, 0}, {4200, 6000, 0}, {4200, 5000, 0}, {4230, 4800, 0}, {4230, 4500, 0},
    {4230, 4000, 0}, {4380, 3900, 0}, {4380, 3500, 0}, {4380, 3000, 0}, {4535, 2900, 0},
    {4535, 2500, 0}, {4535, 2000, 0}, {4535, 1500, 0}, {4545, 1400, 1},
};
static const Step warm_soc20[] = {
    {4120, 3200, 0}, {4120, 3000, 0}, {4120, 2500, 0}, {4120, 2000, 0}, {4120, 1500, 0},
    {4130, 1000, 1},
};
static const Step little_cold_soc55[] = {{4510, 2000, 0}, {4510, 1500, 0}, {4520, 1000, 1}};
static const Step cool_soc55[] = {{4535, 2500, 0}, {4535, 2000, 0}, {4535, 1500, 0}, {4545, 1000, 1}};
static const Step little_cool_soc55[] = {
    {4150, 4000, 0}, {4150, 3500, 0}, {4150, 3000, 0}, {4200, 2900, 0},
    {4535, 2500, 0}, {4535, 2000, 0}, {4535, 1500, 0}, {4545, 1000, 1},
};
static const Step little_cool_high_soc55[] = {
    {4230, 4000, 0}, {4380, 3900, 0}, {4380, 3500, 0}, {4380, 3000, 0}, {4535, 2900, 0},
    {4535, 2500, 0}, {4535, 2000, 0}, {4535, 1500, 0}, {4545, 1000, 1},
};
static const Step little_cold_soc75[] = {{4510, 1500, 0}, {4520, 1000, 1}};
static const Step cool_soc75[] = {{4535, 1500, 0}, {4545, 1000, 1}};
static const Step little_cool_high_soc75[] = {
    {4380, 3000, 0}, {4535, 2900, 0}, {4535, 2500, 0}, {4535, 2000, 0}, {4535, 1500, 0},
    {4545, 1000, 1},
};
static const Step normal_high_soc75[] = {
    {4380, 3500, 0}, {4380, 3000, 0}, {4535, 2900, 0}, {4535, 2500, 0}, {4535, 2000, 0},
    {4535, 1500, 0}, {4545, 1400, 1},
};
static const Step warm_soc75[] = {{4130, 1000, 1}};
static const Step little_cold_soc85[] = {{4520, 1000, 1}};
static const Step little_cool_soc85[] = {{4535, 2000, 0}, {4535, 1500, 0}, {4545, 1000, 1}};
static const Step normal_low_soc85[] = {
    {4535, 2900, 0}, {4535, 2500, 0}, {4535, 2000, 0}, {4535, 1500, 0}, {4545, 1000, 1},
};
static const Step normal_high_soc85[] = {
    {4380, 3000, 0}, {4535, 2900, 0}, {4535, 2500, 0}, {4535, 2000, 0}, {4535, 1500, 0},
    {4545, 1400, 1},
};
static const Step cool_soc90[] = {{4545, 1000, 1}};

static const Curve curves[6][7] = {
    {ERHAI_CURVE(little_cold_soc20), ERHAI_CURVE(cool_soc20), ERHAI_CURVE(cool_soc20),
     ERHAI_CURVE(little_cool_high_soc20), ERHAI_CURVE(little_cool_high_soc20),
     ERHAI_CURVE(normal_high_soc20), ERHAI_CURVE(warm_soc20)},
    {ERHAI_CURVE(little_cold_soc20), ERHAI_CURVE(cool_soc20), ERHAI_CURVE(cool_soc20),
     ERHAI_CURVE(little_cool_high_soc20), ERHAI_CURVE(little_cool_high_soc20),
     ERHAI_CURVE(normal_high_soc20), ERHAI_CURVE(warm_soc20)},
    {ERHAI_CURVE(little_cold_soc55), ERHAI_CURVE(cool_soc55), ERHAI_CURVE(little_cool_soc55),
     ERHAI_CURVE(little_cool_high_soc55), ERHAI_CURVE(little_cool_high_soc20),
     ERHAI_CURVE(normal_high_soc20), ERHAI_CURVE(warm_soc20)},
    {ERHAI_CURVE(little_cold_soc75), ERHAI_CURVE(cool_soc75), ERHAI_CURVE(cool_soc55),
     ERHAI_CURVE(little_cool_high_soc75), ERHAI_CURVE(little_cool_high_soc75),
     ERHAI_CURVE(normal_high_soc75), ERHAI_CURVE(warm_soc75)},
    {ERHAI_CURVE(little_cold_soc85), ERHAI_CURVE(cool_soc75), ERHAI_CURVE(little_cool_soc85),
     ERHAI_CURVE(cool_soc55), ERHAI_CURVE(normal_low_soc85), ERHAI_CURVE(normal_high_soc85),
     ERHAI_CURVE(warm_soc75)},
    {ERHAI_CURVE(little_cold_soc85), ERHAI_CURVE(cool_soc90), ERHAI_CURVE(cool_soc75),
     ERHAI_CURVE(little_cool_soc85), ERHAI_CURVE(little_cool_soc85), ERHAI_CURVE(cool_soc55),
     ERHAI_CURVE(warm_soc75)},
};
#undef ERHAI_CURVE

inline const Curve *select(int soc, int temp) {
    static const int socEnd[] = {20, 35, 55, 75, 85, 90};
    static const int tempEnd[] = {50, 120, 160, 210, 350, 440, 510};
    unsigned s, t;
    if (soc < 0 || soc > 100 || temp < 0) return nullptr;
    for (s = 0; s + 1 < 6; s++)
        if (soc <= socEnd[s]) break;
    for (t = 0; t < 7; t++)
        if (temp < tempEnd[t]) break;
    if (t == 7) return nullptr;
    return &curves[s][t];
}

// SUPERVOOC also accepts equality with the step voltage.
inline unsigned start(const Curve *curve, int mv) {
    unsigned i;
    for (i = 0; i + 1 < curve->count; i++)
        if (mv <= curve->steps[i].mv) break;
    return i;
}

// oplus_spec,full_voltage: the sustained (second) threshold per region.
inline int cellCv(int temp) {
    if (temp >= 440) return 4130;
    if (temp < 50) return 4520;
    if (temp >= 210 && temp < 350) return 4550;
    return 4545;
}

// The board table encodes 2:1 bus mA; other converters apply the matching
// battery-side limit regardless of the negotiated voltage.
inline const Step *entry(int soc, int temp, int mv) {
    const Curve *curve = select(soc, temp);
    if (!curve || mv <= 0 || mv >= cellCv(temp)) return nullptr;
    return &curve->steps[start(curve, mv)];
}
}
