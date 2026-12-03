// SPDX-License-Identifier: GPL-2.0-only
// Origin: yzddmr6/linux-sm8750@923afcd8b90b809a1a2925408b03434fe92df3ce
//   drivers/power/supply/sc8547a.c (Copyright (C) 2020-2023 Oplus; ported to Linux from OnePlusOSS
//   android_kernel_modules_and_devicetree_oneplus_sm8750 e888579, vendor/oplus/kernel/charger/v2/voocphy/phy/
//   oplus_sc8547a.c and oplus_ap_voocphy.c, GPL-2.0-only): the SUPERVOOC session of the primary and secondary
//   SC8547A: PHY arming, the VOOC frame ladder, the delivery monitor, the connector-temperature gate and the exits.
//   The PPS and UFCS paths are not ported.
// The threaded interrupt, the two delayed works and the battery manager's calls of the Linux driver become entry
// points that the caller serialises:
//   step()     the charge model's want (a new attachment detaches first, then the edges of sc8547a_serial_session,
//              sc8547a_serial_buck_sample and the wired_online of sc8547a_probe_status), then whatever of
//              sc8547_btb_work and sc8547_attach_work is due; it returns the status (sc8547a_probe_status) and the
//              delay until it wants to run again,
//   irq()      sc8547_irq_handler and sc8547_voocphy_isr, for a falling edge of the primary's interrupt line,
//   detached() the stop of the serial session followed by sc8547a_detached,
//   suspend()  sc8547a_suspend for both chips.
// Jiffies and nanoseconds are milliseconds. All hardware access goes through Hardware; nothing here locks, sleeps
// or allocates. Module parameters are their Linux defaults.
#pragma once
#include <stdint.h>
#include "ChargeEnvelope.h"
#include "ChargePump.h"
#include "PumpRegisters.h"

namespace erhaipump {
using erhaipower::PumpStatus;
using erhaipower::PumpWant;

// Negative results, with the Linux errno values.
enum : int { kEPERM = -1, kEIO = -5, kEAGAIN = -11, kERANGE = -34, kENODATA = -61 };

struct Hardware {
    void *ctx;
    // chip 0 is the primary pump (the VOOC PHY), 1 the secondary. SMBus byte and word transfers; a word is the low
    // byte at reg and the high byte at reg + 1 (the same transfer as an I2C two-byte block read). 0 or negative.
    int (*read8)(void *ctx, unsigned chip, uint8_t reg, uint8_t *value);
    int (*write8)(void *ctx, unsigned chip, uint8_t reg, uint8_t value);
    int (*read16)(void *ctx, unsigned chip, uint8_t reg, uint16_t *value);
    int (*write16)(void *ctx, unsigned chip, uint8_t reg, uint16_t value);
    // The connector's D+/D- to the primary pump (true) or back to the SoC (false). 0 or negative.
    int (*routeDpdm)(void *ctx, bool pump);
    // A connector NTC in milli-degrees C: 0 the battery connector, 1 the USB connector. 0 or negative.
    int (*connectorTemp)(void *ctx, unsigned which, int *mc);
    uint64_t (*nowMs)(void *ctx);
    uint16_t (*random)(void *ctx);
};

struct Gauge {
    bool known = false;
    int soc = 0;          // %
    int temp = 0;         // 0.1 C
    int mv = 0, ma = 0;   // cell voltage; current, charging positive
    uint32_t ageMs = 0;   // how long ago the gauge was read
};

struct Input {
    PumpWant want;                  // want.online starts the connector monitor, want.attachment detaches on a change
    Gauge gauge;
    int fastChgType = -1;           // battmgr USB property 26 (VOOC_FAST_CHG_TYPE), negative when unknown
    int realType = -1;              // battmgr USB property 11 (USB_REAL_TYPE), negative when unknown
    uint64_t irqPendingSinceMs = 0; // a falling edge seen and not yet passed to irq(), 0 none
};

struct Output {
    PumpStatus status;
    uint32_t nextMs = 0;            // call step() again within this many ms
    bool recheck = false;           // the charge model should run now
};

class Session {
public:
    // No defaults: a value out of range (zero included) leaves the session not ready.
    struct Config {
        uint32_t batteryOvpUV = 0;  // southchip,battery-overvoltage-microvolt (3.5-5.075 V, 25 mV steps)
        uint32_t inputOcpUA = 0;    // southchip,input-overcurrent-microamp (1.2-5.7 A, 300 mA steps)
    };
    static constexpr uint32_t kIdle = UINT32_MAX;

    // Telemetry.
    const char *lastExit = nullptr, *lastRetry = nullptr;
    unsigned exits = 0, rehandshakes = 0, rxErrors = 0, txErrors = 0, missedAsks = 0;
    int model() const { return modelReceived_ ? modelVer_ : -1; }
    unsigned requestCode() const { return serialRequest_; }

    // The range checks of sc8547a_probe on the device tree values (L3962-3973).
    Session(const Hardware &hw, const Config &config) : hw_(hw) {
        configOk_ = config.batteryOvpUV >= 3500000 && config.batteryOvpUV <= 5075000 &&
                    config.batteryOvpUV % 25000 == 0 && config.inputOcpUA >= 1200000 &&
                    config.inputOcpUA <= 5700000 && config.inputOcpUA % 300000 == 0;
        for (unsigned i = 0; i < 2 && configOk_; ++i) {
            chip_[i].index = i;
            chip_[i].slave = i == 1;
            chip_[i].ovp = uint8_t((config.batteryOvpUV - 3500000) / 25000);
            chip_[i].ocp = uint8_t((config.inputOcpUA - 1200000) / 300000);
        }
    }

    // sc8547a_probe for both chips: the device id, the register reset and the base configuration. A session can be
    // opened only when both answered and the caller holds the primary's interrupt and the D+/D- switch.
    // An invalid Config fails before any chip access, as the device tree checks precede it in Linux.
    bool probe(bool irqAttached, bool switchPresent) {
        now_ = hw_.nowMs(hw_.ctx);
        ready_ = false;
        if (!configOk_) return false;
        bool ok = true;
        for (Chip &c : chip_) ok = ok && checkDeviceId(c) && !hardwareInit(c);
        ready_ = ok && irqAttached && switchPresent;
        return ready_;
    }

    Output step(const Input &in) {
        now_ = hw_.nowMs(hw_.ctx);
        // Every report says which want it answers, also one cut short by a pending detach.
        seen_ = in.want.sequence;
        // The model ended the attachment (battmgr's offline: the serial stop, then sc8547a_detached). Nothing else
        // runs until the detach is complete.
        if (in.want.attachment != attachment_) {
            if (detached()) return output();
            attachment_ = in.want.attachment;
        }
        // sc8547a_probe_status: a wired source starts the connector monitor.
        if (in.want.online && !btb_.online) {
            btb_.online = true;
            btb_.due = btb_.tripped ? now_ + kBtbTripMs : now_;
        }
        // sc8547a_serial_session: open on the rising edge, close until closed while not wanted.
        if (in.want.session && !wanted_) opening_ = true;
        if (!in.want.session) opening_ = false;
        wanted_ = in.want.session;
        if (started_ && (!wanted_ || state_ == Off)) close();
        if (opening_ && !started_) {
            opening_ = false;
            result_ = open() ? PumpStatus::Failed : PumpStatus::Idle;
        }
        // A session that ended itself with the stop unconfirmed finishes it when the fence is over.
        if (started_ && state_ == Done && stopping_ && !fenced()) finishStop();
        if (in.want.buckSampled) buckSample(in.want.buckUA);
        if (btb_.online && now_ >= btb_.due) btbWork();
        if (attachScheduled_ && now_ >= attachAt_) attachWork(in);
        return output();
    }

    // The threaded handler of the primary's falling edge; arrivedMs is when the edge was seen. Returns true when
    // step() should run now (a timed-out exchange for the monitor, or a curve for the charge model).
    // Nothing touches the chips while a stop is pending: during its fence (as in Linux) and until step() finished it.
    bool irq(uint64_t arrivedMs) {
        now_ = hw_.nowMs(hw_.ctx);
        immediate_ = false;
        if (!stopping_) {
            collectFaults(chip_[0]);
            bool handled = false;
            if (started_ && armed_ && (state_ == Identify || state_ == Deliver)) handled = voocphyIsr(arrivedMs);
            if (!handled) {
                uint8_t state;
                read8(chip_[0], sc8547a::kConverterStatus, &state);
            }
        }
        return immediate_ || recheck_;
    }

    // The serial stop and sc8547a_detached: the attachment ended. Nonzero while the pumps cannot be stopped yet;
    // call again after the delay step() reports. It clears the kept result, and a session still wanted afterwards
    // opens again as a new one.
    int detached() {
        now_ = hw_.nowMs(hw_.ctx);
        const int ret = started_ ? close() : 0;
        wanted_ = opening_ = false;
        result_ = PumpStatus::Idle;
        sourceLost_ = false;
        btbOffline();
        btb_.tripped = false;
        responded_ = false;
        rehandshakes = missedAsks = rxErrors = txErrors = 0;
        protection_ = false;
        chip_[0].faults = chip_[1].faults = 0;
        return ret;
    }

    // sc8547a_suspend for both chips: stop the session, the pumps and the PHY. Nonzero leaves the pumps running.
    // A session still wanted after the wake opens again, as battmgr's next poll would.
    int suspend() {
        now_ = hw_.nowMs(hw_.ctx);
        if (started_) {
            const int ret = close();
            if (ret) return ret;
        }
        wanted_ = opening_ = false;
        attachScheduled_ = false;
        btbOffline();
        state_ = Off;
        deliver_ = enable_ = false;
        const int primary = resetVoocphy(chip_[0]), secondary = resetVoocphy(chip_[1]);
        return primary ? primary : secondary;
    }

    // Set around a blocking gauge read of the caller while a session runs: frames then keep the pumps fed.
    void gaugeBusy(bool busy) { gaugeReading_ = busy; }

private:
    // sc8547a.c constants.
    static constexpr uint64_t kIdentifyMs = 4000;      // identify_ms, SC8547_AUTO_IDENTIFY_MS
    static constexpr unsigned kIdentifyRetries = 3;    // identify_retries
    static constexpr int kFastChgSvoocMin = 2;         // adsp_fastchg_svooc_min
    static constexpr int kVoocRealType = 9;            // adsp_vooc_real_type
    static constexpr uint64_t kAttachSettleMs = 300, kAttachPollMs = 250;
    static constexpr uint64_t kCurveSampleMs = 500, kSustainedMs = 5000, kCommuTimeoutMs = 200;
    static constexpr uint64_t kWatchdogMs = 1000;      // REG09 0x13
    static constexpr uint32_t kGaugeMaxAgeMs = 1000;   // not in Linux, which reads the gauge on every tick
    static constexpr int kStepDebounce = 4, kReservoMax = 4;
    static constexpr int kCellOvpMv = 4600, kCpOvpCeilingMv = 4800, kIbusAbortMa = 8000, kBatteryAbortMa = 13600;
    static constexpr int kRestartMarginMv = 110, kRestartMarginCeilMv = 700, kCellMinValidMv = 2500;
    static constexpr int kSlaveEngageMa = 1400, kSlaveDisengageMa = 1100, kLegLimitMa = 4500;
    static constexpr int kUcpArmMa = 600, kLowIbusMa = 300;
    static constexpr unsigned kCodeCeiling = 61;       // SC8547_AUTO_CODE_CEILING: 24924, 11 V at 6.1 A for 67 W
    static constexpr int kVbusLowMv = 100, kVbusHighMv = 200, kNormalVbusMinMv = 2000, kNormalVbatMinMv = 2000;
    static constexpr int kVbattBase = 3404, kVbattDiv = 10, kVbattMax = 4654;
    static constexpr unsigned kChangeCurPolls = 5, kRequestMarginMa = 400, kOverRequestSamples = 10;
    static constexpr int kBtbHotMc = 80000;
    static constexpr unsigned kBtbRunMs = 800, kBtbTripMs = 10000, kBtbEntryMs = 10;
    static constexpr int kTempRangeHyst = 10, kTempRangeHigh = 20;

    // VOOC frame protocol.
    enum : uint8_t {
        kGetBattVol = 0x01, kIsVbusOk = 0x02, kAskCurrentLevel = 0x03, kAskFastchgOrNot = 0x04, kTellModel = 0x05,
        kTellUsbBad = 0x09, kAskApStatus = 0x0a, kIdentification = 0x0c, kAskBatModel = 0x0d,
        kAdapterCheckCommu = 0xf1, kTellModelProcess = 0xf2, kAskBattSysProcess = 0xf3, kUnknownCmd = 0xff,
    };
    static constexpr uint16_t kIsVbusOkPredataSvooc = 0x2002;
    static constexpr uint8_t kRxDataDone = 1u << 1, kTxDataDone = 1u << 0, kTxDataWrFail = 1u << 3;
    static constexpr uint8_t kVooc2Head = 0x05, kVooc3Head = 0x03, kSvoocHead = 0x04;
    static constexpr uint8_t kVooc3InvertHead = 0x06, kSvoocInvertHead = 0x01, kInvertHeadMask = 0x07;
    static constexpr uint8_t kTx0Bit3To6 = 0x78, kTx0Bit3To7 = 0xf8, kTx1Bit0To1 = 0x03;
    static constexpr uint8_t kTx0Bit3 = 0x08, kTx0Bit4 = 0x10, kTx0Bit5 = 0x20, kTx0Bit6 = 0x40, kTx0Bit7 = 0x80;
    static constexpr uint8_t kTx1Bit0 = 0x01, kTx1Bit1 = 0x02;
    static constexpr uint8_t kVooc2CircuitRL = 0x04, kSvoocCircuitRL = 0x06, kNoVooc3CircuitRL = 0x0c;

    enum State : uint8_t { Off, Identify, Deliver, Declined, Done };
    enum Adapter : uint8_t { AdapterUnknown, Vooc20, Vooc30, Svooc };
    enum Vbus : uint8_t { VbusLow, VbusNormal, VbusHigh };

    struct Chip {
        unsigned index = 0;
        bool slave = false;
        uint8_t ovp = 0, ocp = 0;
        bool monitorFaults = false;   // monitor_pump_faults
        uint8_t faults = 0;           // pump_faults
        bool ucpArmed = false;        // serial_ucp_armed
    };
    struct Btb {
        bool online = false, valid = false, admitted = false, tripped = false;
        unsigned hotCount = 0;
        uint64_t due = 0;
    };

    Hardware hw_;
    Chip chip_[2];
    Btb btb_;
    uint64_t now_ = 0;
    bool configOk_ = false, ready_ = false;

    // The caller's side of the seam.
    uint32_t attachment_ = 0;
    uint32_t seen_ = 0;             // PumpWant::sequence of the want of the last step()
    int lastVbusMv_ = -1;           // the primary's last VBUS reading in this session, -1 none
    bool sourceLost_ = false;       // the last session ended with VBUS gone
    PumpStatus::End result_ = PumpStatus::Idle;   // of the last closed session, or of a refused open
    bool wanted_ = false, opening_ = false, tail_ = false;
    bool recheck_ = false, immediate_ = false, gaugeReading_ = false;
    bool attachScheduled_ = false;
    uint64_t attachAt_ = 0;

    // Watchdog fence after a failed pump stop (pump_stopping, pump_off_at).
    bool stopping_ = false;
    uint64_t offAt_ = 0;

    // VOOC protocol engine.
    bool started_ = false, enable_ = false, deliver_ = false, curveSent_ = false, allowSent_ = false;
    bool buckReady_ = false, cpEnabled_ = false, hwProfileSet_ = false, armed_ = false;
    uint64_t allowDeadline_ = 0;
    uint8_t firstRequest_ = 0;
    unsigned currCode_ = 1;               // SC8547_CURR_CODE_MIN
    Vbus vbusStatus_ = VbusLow;
    Adapter adapter_ = AdapterUnknown;
    uint8_t voocHead_ = kSvoocInvertHead;
    bool moveHead_ = false;
    uint8_t rx_ = 0, flag_ = 0, tx_[2] = {}, mesg_ = 0, askCmd_ = kUnknownCmd, preAskCmd_ = kUnknownCmd;
    uint8_t randL_ = 0, randH_ = 0;
    bool randStart_ = false;
    uint16_t codeLocal_ = 0, codeFar_ = 0;
    uint8_t codeTempL_ = 0, codeTempH_ = 0;
    uint8_t askCheckCount_ = 0, checkCommuCount_ = 0, modelCount_ = 0, modelVer_ = 0, askBattSys_ = 0;
    unsigned adapterCap_ = 0;
    bool modelReceived_ = false, checkOk_ = false;

    // Monitor.
    State state_ = Off;
    uint64_t identifyDeadline_ = 0;
    const erhaipower::envelope::Curve *curve_ = nullptr;
    int curveTemp_ = 0, curveEntryTemp_ = 0, curveEntrySoc_ = 0;
    uint64_t curveNextSample_ = 0;
    unsigned curveFullCount_ = 0;
    bool curveSampled_ = false;
    erhaipower::envelope::SvoocLcf lcf_;
    int curveTempBounds_[6] = {};
    unsigned thermalMa_ = 0, curveMa_ = 0;
    unsigned curveIdx_ = 0;
    bool protection_ = false, responded_ = false, quiesced_ = false;
    unsigned adcOverCount_ = 0, legOverCount_ = 0;
    uint64_t nextLegCheck_ = 0;
    bool slaveCheckPending_ = false, slaveTrouble_ = false;
    unsigned lowIbusCount_ = 0;
    bool frameSeen_ = false;
    uint64_t lastFrameMs_ = 0, fedAt_ = 0;
    int masterEnabled_ = -1, slaveEnabled_ = -1, serialReg06_ = -1;
    uint64_t loadSince_ = 0;
    bool loadSeen_ = false;
    uint8_t changePolls_ = 0, notifiedCode_ = 0;
    int adapterVbatMv_ = 0;
    uint8_t serialRequest_ = 0, pendingRequest_ = 0;
    bool requestPending_ = false, askedCurrent_ = false, retryCurrent_ = false;
    unsigned adjustFailures_ = 0, aboveRequestCount_ = 0;
    uint64_t nextCurrentSample_ = 0;
    int stepCount_ = 0, reservoCount_ = 0;
    unsigned identRetries_ = 0;
    bool sawAny_ = false;
    uint64_t slaveNextSample_ = 0, slaveOnSince_ = 0;
    unsigned slaveLowCount_ = 0;

    static int imin(int a, int b) { return a < b ? a : b; }
    static int imax(int a, int b) { return a > b ? a : b; }
    static unsigned umin(unsigned a, unsigned b) { return a < b ? a : b; }

    // ---- the seam ----

    // end: Running from the open until the pumps are confirmed off and the PHY and D+/D- are released, by the
    // session's own end or by the close (the pump path owns D+/D- and may switch). Then the result: Declined, Tail
    // or Failed, kept after the close until the next open or detached(); Failed also for a refused open (connector
    // not admitted, protection latched); Idle for a session the model closed before it had a result.
    PumpStatus status() const {
        PumpStatus s;
        s.ready = ready_;
        s.responded = responded_;
        s.blocked = !btbAllows();
        s.faulted = protection_;
        s.sourceLost = sourceLost_;
        if (state_ == Deliver && deliver_) {
            s.delivering = true;
            s.needsBuckOff = curveSent_;
            s.buckReady = buckReady_;
        }
        if (!started_) s.end = result_;
        else if (!stopping_ && (state_ == Declined || state_ == Done)) s.end = ended();
        else s.end = PumpStatus::Running;
        return s;
    }
    PumpStatus::End ended() const {
        if (state_ == Declined) return PumpStatus::Declined;
        if (state_ == Done) return tail_ ? PumpStatus::Tail : PumpStatus::Failed;
        return PumpStatus::Idle;
    }
    Output output() {
        Output out;
        out.status = status();
        out.status.seen = seen_;
        out.nextMs = next();
        out.recheck = recheck_;
        recheck_ = false;
        return out;
    }

    uint32_t next() const {
        uint64_t at = UINT64_MAX;
        if (btb_.online && btb_.due < at) at = btb_.due;
        if (attachScheduled_ && attachAt_ < at) at = attachAt_;
        // A pending stop resumes at the fence end, also in a session that ended itself and is still wanted.
        if (started_ && (stopping_ || !wanted_ || state_ == Off)) {
            const uint64_t retry = stopping_ ? offAt_ : now_ + kAttachPollMs;
            if (retry < at) at = retry;
        }
        if (at == UINT64_MAX) return kIdle;
        return at <= now_ ? 0 : uint32_t(at - now_);
    }

    // sc8547a_serial_session(true). The caller never opens a started session.
    int open() {
        lastVbusMv_ = -1;
        sourceLost_ = false;
        if (!btbAllows()) return kEAGAIN;
        if (protection_) return kEPERM;
        if (!ready_) return kEAGAIN;
        state_ = Identify;
        for (int &b : curveTempBounds_) b = 0;
        quiesced_ = false;
        adcOverCount_ = 0;
        armed_ = false;
        identRetries_ = 0;
        serialClearSample();
        modelReceived_ = false;
        reservoCount_ = 0;
        slaveLowCount_ = 0;
        tail_ = false;
        started_ = true;
        attachScheduled_ = true;
        attachAt_ = now_ + kAttachSettleMs;
        return 0;
    }

    // sc8547a_serial_session(false).
    int close() {
        attachScheduled_ = false;
        if (state_ == Identify || state_ == Deliver) serialEnd("route-released");
        if (state_ != Off) result_ = ended();   // kept once closed
        state_ = Off;
        enable_ = deliver_ = cpEnabled_ = false;
        const int ret = serialOff();
        if (ret) return ret;
        resetVoocphy(chip_[0]);
        const int route = hw_.routeDpdm(hw_.ctx, false);
        if (!route) started_ = false;
        return route;
    }

    // sc8547a_serial_buck_sample: called by the model only after the firmware acknowledged ICL = 0.
    void buckSample(int32_t ua) {
        // The suspended PMIC reports zero or one 3 mA ADC step.
        if (state_ == Deliver && curveSent_ && !buckReady_) buckReady_ = ua >= 0 && ua <= 3000;
    }

    // ---- register access ----

    bool fenced() const { return stopping_ && now_ < offAt_; }
    int read8(Chip &c, uint8_t reg, uint8_t *v) { return fenced() ? kEAGAIN : hw_.read8(hw_.ctx, c.index, reg, v); }
    int write8(Chip &c, uint8_t reg, uint8_t v) { return fenced() ? kEAGAIN : hw_.write8(hw_.ctx, c.index, reg, v); }
    int read16(Chip &c, uint8_t reg, uint16_t *v) { return fenced() ? kEAGAIN : hw_.read16(hw_.ctx, c.index, reg, v); }
    int write16(Chip &c, uint8_t reg, uint16_t v) { return fenced() ? kEAGAIN : hw_.write16(hw_.ctx, c.index, reg, v); }
    int updateBits(Chip &c, uint8_t reg, uint8_t mask, uint8_t val) {
        uint8_t tmp;
        const int ret = read8(c, reg, &tmp);
        return ret ? ret : write8(c, reg, uint8_t((tmp & ~mask) | (val & mask)));
    }
    // Two ADC bytes, high first.
    int adc(Chip &c, uint8_t reg, unsigned *code) {
        uint16_t w;
        const int ret = read16(c, reg, &w);
        if (ret) return ret;
        *code = unsigned(w & 0xff) << 8 | w >> 8;
        return 0;
    }
    int getVbus(Chip &c) {
        unsigned code;
        const int ret = adc(c, sc8547a::kVbus.reg, &code);
        if (ret) return ret;
        const int mv = int((code & 0x0fff) * 375 / 100);
        if (!c.slave) lastVbusMv_ = mv;
        return mv;
    }
    // Only valid while the pump is switching.
    int getIbus(Chip &c) {
        unsigned code;
        const int ret = adc(c, sc8547a::kIbus.reg, &code);
        return ret ? ret : int(code * 1875 / 1000);
    }
    int getOutputMv(Chip &c, uint8_t reg) {
        unsigned code;
        const int ret = adc(c, reg, &code);
        return ret ? ret : int(code * 125 / 100);
    }
    int getVbat(Chip &c) { return getOutputMv(c, sc8547a::kVbat.reg); }

    // ---- pump control ----

    int regReset(Chip &c) {
        c.monitorFaults = false;
        c.faults = 0;
        return updateBits(c, sc8547a::kChgCtrl, sc8547a::kRegReset, sc8547a::kRegReset);
    }
    bool checkDeviceId(Chip &c) {
        uint8_t v = 0;
        return !read8(c, sc8547a::kDeviceIdReg, &v) && v == sc8547a::kDeviceId;
    }
    bool btbAllows() const { return btb_.online && btb_.admitted && btb_.valid && !btb_.tripped; }

    int setChgEnable(Chip &c, bool enable) {
        using namespace sc8547a;
        if (enable && !btbAllows()) return kEAGAIN;
        if (enable && !c.slave && !c.monitorFaults && btb_.hotCount) {
            // A new session must pass the entry checks even on a warm replug.
            btb_.admitted = false;
            btb_.hotCount = 0;
            btb_.due = now_;
            return kEAGAIN;
        }
        // REG0F can hold reset and idle flags: drain it right before CHG_EN, never on a refresh.
        if (enable && !c.monitorFaults) {
            uint8_t stale;
            const int ret = read8(c, kFlags, &stale);
            if (ret) return ret;
            c.faults = 0;
        }
        const int ret = write8(c, kChgCtrl, uint8_t((enable ? kChgEn : 0) | (c.slave ? 1 : 0)));
        if (!ret) c.monitorFaults = enable;
        return ret;
    }
    int setAdcEnable(Chip &c, bool enable) { return write8(c, sc8547a::kAdcCtrl, enable ? 0x80 : 0x00); }

    // A sequence of writes that goes on after a failure and returns the first error.
    struct Seq {
        int err = 0;
        void operator()(int ret) { if (ret && !err) err = ret; }
    };

    int initDevice(Chip &c) {
        using namespace sc8547a;
        Seq s;
        s(write8(c, kAdcCtrl, 0x00));                       // ADC disable
        s(write8(c, kVacOvp, 0x01));                        // VAC_OVP 12 V
        s(write8(c, kVbusOvp, 0x50));                       // VBUS_OVP 10 V
        s(write8(c, kVbatOvp, uint8_t(0x20 | (c.ovp & 0x1f))));
        s(write8(c, kIbusOcpUcp, uint8_t(0x10 | (c.ocp & 0x0f))));
        s(write8(c, kBatOcp, 0xbf));
        s(write8(c, kVoocCtrl, 0x00));                      // VOOC disable
        s(write8(c, kReg3a, 0x60));
        s(updateBits(c, kModeWatchdog, 0x10, 0x10));        // IBUS_UCP_RISE mask
        s(write8(c, kInsertMask, 0x02));                    // mask insert irq
        s(write8(c, kOtgEn, 0x04));
        return s.err;
    }
    int hardwareInit(Chip &c) {
        const int ret = regReset(c);
        return ret ? ret : initDevice(c);
    }
    int initVooc() {
        using namespace sc8547a;
        Chip &m = chip_[0];
        int ret = hardwareInit(m);
        if (!ret) ret = write16(m, kPredata, 0);
        if (!ret) ret = updateBits(m, kReg3a, 0x40, 0x40);
        if (!ret) ret = write8(m, kDpdmCtrl, 0x21);
        if (!ret) ret = write8(m, kReg22, 0);
        if (!ret) ret = write8(m, kLooseDetect, 0xd1);
        if (!ret) ret = write8(m, kVoocIrqMask, 0x05);
        return ret;
    }
    // The SVOOC constant-current profile (vendor sc8547_svooc_hw_setting). The watchdog is armed with CHG_EN.
    int svoocHwSetting() {
        using namespace sc8547a;
        Chip &m = chip_[0];
        Seq s;
        s(write8(m, kVacOvp, 0x01));
        s(write8(m, kVbusOvp, 0x50));
        s(write8(m, kIbusOcpUcp, uint8_t(0x10 | (m.ocp & 0x0f))));
        s(write8(m, kAdcCtrl, 0x80));                       // ADC enable
        s(write8(m, kReg0d, 0x70));
        s(write8(m, kLooseDetect, 0xd1));
        s(write8(m, kReg3a, 0x60));
        // UCP and the soft-start timeout off for the pickup at near-zero current.
        s(updateBits(m, kIbusOcpUcp, 0x80, 0x80));
        s(updateBits(m, kSoftStart, 0xe0, 0));
        return s.err;
    }
    // Tear down the VOOC PHY; the watchdog stays armed when the pump-off write did not complete.
    int resetVoocphy(Chip &c) {
        using namespace sc8547a;
        const int ret = setChgEnable(c, false);
        if (ret) return ret;
        Seq s;
        s(updateBits(c, kModeWatchdog, kWatchdogMask, 0));
        s(write8(c, kVbatOvp, uint8_t(0x20 | (c.ovp & 0x1f))));
        s(write8(c, kVacOvp, 0x01));
        s(write8(c, kVbusOvp, 0x50));
        s(write8(c, kIbusOcpUcp, uint8_t(0x10 | (c.ocp & 0x0f))));
        s(write8(c, kAdcCtrl, 0x00));                       // ADC off
        s(write8(c, kTxBuffer, 0x00));
        s(write8(c, kTxBufferHigh, 0x00));
        s(write8(c, kVoocIrqMask, 0x7f));                   // mask VOOC irq
        s(write8(c, kDpdmCtrl, 0xc0));                      // D+ HiZ
        s(write8(c, kVoocCtrl, 0x00));                      // VOOC disable
        s(write16(c, kPredata, 0));
        s(write8(c, kInsertMask, 0x02));
        s(write8(c, kOtgEn, 0x04));
        return s.err;
    }

    // REG0F is read to clear: keep OVP/OCP of an enabled pump.
    int collectFaults(Chip &c) {
        uint8_t flags;
        const int ret = read8(c, sc8547a::kFlags, &flags);
        if (!ret && c.monitorFaults) c.faults |= flags & 0xf8;
        return ret;
    }
    int takeFaults() {
        Chip &m = chip_[0], &s = chip_[1];
        int flags = 0;
        const int ret = collectFaults(m);
        if (m.monitorFaults) flags = m.faults;
        m.faults = 0;
        collectFaults(s);   // a missing secondary sample cannot erase a real primary fault
        if (s.monitorFaults) flags |= s.faults;
        s.faults = 0;
        return flags ? flags : ret;
    }
    // A failed pump-off transfer may have taken effect: no register access for a full watchdog period, counted
    // from after the failed transfers (L1252), not from the start of this entry.
    void waitForWatchdog() {
        offAt_ = hw_.nowMs(hw_.ctx) + kWatchdogMs + 1;
        stopping_ = true;
    }

    int slaveHwSetting() {
        using namespace sc8547a;
        Chip &s = chip_[1];
        s.ucpArmed = false;
        int ret = write8(s, kVacOvp, 0x01);
        if (!ret) ret = write8(s, kVbusOvp, 0x50);
        if (!ret) ret = write8(s, kIbusOcpUcp, uint8_t(0x10 | (s.ocp & 0x0f)));
        if (!ret) ret = write8(s, kModeWatchdog, 0x03);    // watchdog 1000 ms
        if (!ret) ret = write8(s, kSecondaryVoocCtrl, 0x40);
        if (!ret) ret = write8(s, kAdcCtrl, 0x80);
        if (!ret) ret = setChgEnable(s, false);
        if (!ret) ret = write8(s, kReg0d, 0x70);
        if (!ret) ret = updateBits(s, kIbusOcpUcp, 0x80, 0x80);
        if (!ret) ret = updateBits(s, kSoftStart, 0xe0, 0);
        return ret;
    }
    int slaveCpEnable(bool on) {
        Chip &s = chip_[1];
        if (on) {
            int ret = write8(s, sc8547a::kModeWatchdog, sc8547a::kSvoocWatchdog);
            if (!ret) ret = write8(s, sc8547a::kAdcCtrl, 0x80);
            if (ret) return ret;
        }
        return setChgEnable(s, on);
    }
    // Keep both converters fed; a secondary with an unknown enable readback is fed as well.
    int serialFeed() {
        if (!cpEnabled_ || state_ != Deliver || stopping_) return 0;
        Chip &m = chip_[0], &s = chip_[1];
        const int master = write8(m, sc8547a::kModeWatchdog, sc8547a::kSvoocWatchdog);
        int slave = 0;
        if (s.monitorFaults || slaveEnabled_) {
            slave = write8(s, sc8547a::kModeWatchdog, sc8547a::kSvoocWatchdog);
            if (!slave) slave = setAdcEnable(s, true);
        }
        if (!master && !slave) fedAt_ = now_;
        return master ? master : slave;
    }
    int slaveEnabled() {
        uint8_t v;
        const int ret = read8(chip_[1], sc8547a::kChgCtrl, &v);
        return ret ? ret : !!(v & sc8547a::kChgEn);
    }
    int slaveReset() {
        Chip &s = chip_[1];
        int ret = setChgEnable(s, false);
        if (!ret) ret = updateBits(s, sc8547a::kModeWatchdog, sc8547a::kWatchdogMask, 0);
        if (!ret) ret = setAdcEnable(s, false);
        return ret;
    }
    int serialOff() {
        if (quiesced_) return 0;
        if (stopping_) {
            if (fenced()) return kEAGAIN;
            // No register access since the failed stop.
            stopping_ = false;
            chip_[0].monitorFaults = chip_[1].monitorFaults = false;
            quiesced_ = true;
            return 0;
        }
        const int master = setChgEnable(chip_[0], false);
        const int slave = slaveReset();
        if (master || slave) {
            waitForWatchdog();
            return kEAGAIN;
        }
        quiesced_ = true;
        return 0;
    }

    // ---- VOOC frames ----

    static void writeMesgMask(uint8_t mask, uint8_t &p, uint8_t data) {
        data = uint8_t(data << __builtin_ctz(mask));
        p = uint8_t((p & ~mask) | (data & mask));
    }
    // Bit-reverse the 10-bit payload (tx[1] bits 1:0, tx[0]); a move-head frame shifts it right by one.
    void convertTx(bool move) {
        const unsigned src = unsigned(tx_[1] & kTx1Bit0To1) << 8 | tx_[0];
        unsigned des = 0;
        for (unsigned i = 0; i < 10; i++) des |= ((src >> i) & 1u) << (9 - i);
        if (move) des >>= 1;
        tx_[1] = uint8_t((des >> 8) & kTx1Bit0To1);
        tx_[0] = uint8_t(des & 0xff);
    }
    // The frame head gives the adapter type, the rest the 4-bit ask.
    int getMesgFromAdapter() {
        const uint8_t head = uint8_t((rx_ & 0xe0) >> 5);
        uint8_t move = uint8_t((rx_ & 0x70) >> 4);
        if (head == kVooc2Head && move == kVooc3Head) move = 0;
        moveHead_ = false;
        if (head == kSvoocHead || move == kSvoocHead) {
            moveHead_ = head != kSvoocHead;
            voocHead_ = kSvoocInvertHead;
            adapter_ = Svooc;
        } else if (head == kVooc3Head || move == kVooc3Head) {
            moveHead_ = head != kVooc3Head;
            voocHead_ = kVooc3InvertHead;
            adapter_ = Vooc30;
        } else if (head == kVooc2Head || move == kVooc2Head) {
            // The 0xA8 sync frame has a VOOC2 head for every adapter; erhai answers it with SVOOC framing.
            moveHead_ = head != kVooc2Head;
            voocHead_ = kSvoocInvertHead;
            adapter_ = Svooc;
        } else {
            return kEIO;
        }
        mesg_ = moveHead_ ? uint8_t(rx_ & 0x0f) : uint8_t((rx_ & 0x1e) >> 1);
        sawAny_ = true;
        return 0;
    }
    // The allow bit only after the curve and a buck sample: allowing up front silences the adapter.
    void handleAskFastchgOrNot() {
        const uint8_t allow = enable_ && curveSent_ && buckReady_ ? 1 : 0;
        const uint8_t rl = adapter_ == Vooc20 ? kVooc2CircuitRL : adapter_ == Vooc30 ? kNoVooc3CircuitRL : kSvoocCircuitRL;
        writeMesgMask(kTx0Bit3To7, tx_[0], uint8_t(rl | allow));
        writeMesgMask(kTx1Bit0To1, tx_[1], 0);
        randStart_ = true;
    }
    void calcIdentificationCode() {
        const uint8_t l = uint8_t(((randL_ >> 6) & 1) | ((randL_ >> 4) & 1) << 1 | ((randH_ >> 6) & 1) << 2 |
                                  (randL_ & 1) << 3 | (randH_ & 1) << 4);
        const uint8_t h = uint8_t(((randH_ >> 4) & 1) | ((randL_ >> 2) & 1) << 1);
        codeLocal_ = uint16_t(randH_ << 9 | randL_ << 1);
        writeMesgMask(kTx0Bit3To7, tx_[0], l);
        writeMesgMask(kTx1Bit0To1, tx_[1], h);
        codeTempL_ = uint8_t(((randL_ >> 3) & 1) | ((randH_ >> 5) & 1) << 1 | ((randL_ >> 5) & 1) << 2 |
                             ((randH_ >> 1) & 1) << 3 | ((randH_ >> 2) & 1) << 4);
        codeTempH_ = uint8_t(((randL_ >> 1) & 1) | ((randH_ >> 3) & 1) << 1);
    }
    void handleIdentification() {
        if (!askCheckCount_ || !randStart_) return;
        askCheckCount_--;
        checkCommuCount_ = 6;
        const uint16_t rnd = hw_.random(hw_.ctx);
        randL_ = rnd & 0x7f;
        randH_ = (rnd >> 8) & 0x7f;
        askCmd_ = kAdapterCheckCommu;
        calcIdentificationCode();
    }
    // The adapter echoes the code back four bits at a time.
    void handleCheckCommu() {
        switch (checkCommuCount_) {
        case 5:
            writeMesgMask(kTx0Bit3To7, tx_[0], codeTempL_);
            writeMesgMask(kTx1Bit0To1, tx_[1], codeTempH_);
            break;
        case 4: codeFar_ = uint16_t(mesg_ << 12); writeMesgMask(kTx0Bit5, tx_[0], 1); break;
        case 3: codeFar_ |= uint16_t(mesg_ << 8); writeMesgMask(kTx0Bit5, tx_[0], 1); break;
        case 2: codeFar_ |= uint16_t(mesg_ << 4); writeMesgMask(kTx0Bit5, tx_[0], 1); break;
        case 1:
            codeFar_ = uint16_t((codeFar_ | mesg_) & 0xfefe);
            if (codeFar_ == codeLocal_) checkOk_ = true;
            writeMesgMask(kTx0Bit5, tx_[0], 1);
            askCmd_ = kUnknownCmd;
            break;
        default: break;
        }
    }
    void handleTellModel() {
        modelCount_ = 3;
        askCmd_ = kTellModelProcess;
        writeMesgMask(kTx0Bit4, tx_[0], 1);
        writeMesgMask(kTx0Bit6, tx_[0], 1);
    }
    void handleTellModelProcess() {
        if (modelCount_ == 2) {
            modelVer_ = uint8_t(mesg_ << 4);
            writeMesgMask(kTx0Bit5, tx_[0], 1);
        } else if (modelCount_ == 1) {
            writeMesgMask(kTx0Bit5, tx_[0], 1);
            modelVer_ = uint8_t((modelVer_ | mesg_) & 0x7f);
            modelReceived_ = true;
            askCmd_ = kUnknownCmd;
        }
    }
    void handleAskBatModel() {
        askBattSys_ = 6 + 1;
        askCmd_ = kAskBattSysProcess;
        writeMesgMask(kTx0Bit3To6, tx_[0], 0x0c);   // BATT_SYS_VOL_CUR_PAIR
    }
    // One curve row a frame, last row first.
    void handleAskBattSysProcess() {
        if (!askBattSys_ || askBattSys_ > 6) return;
        const uint8_t *row = erhaipower::envelope::svoocBattSys[askBattSys_ - 1];
        writeMesgMask(kTx0Bit3To7, tx_[0], uint8_t(row[0] | row[1] << 1 | row[2] << 2 | row[3] << 3 | row[4] << 4));
        writeMesgMask(kTx1Bit0To1, tx_[1], uint8_t(row[5] | row[6] << 1));
        if (askBattSys_ == 1) {
            const bool firstCurve = !curveSent_;
            askCmd_ = kUnknownCmd;
            curveSent_ = true;
            // The next ASK_FASTCHG can grant permission; the buck must be off by then.
            if (firstCurve && deliver_) allowDeadline_ = now_ + kIdentifyMs;
        }
    }
    // The pump input against the 2:1 window 2 * Vbat + 100..200 mV.
    void vbusVbattDetect() {
        const int vbus = getVbus(chip_[0]), vbat = getVbat(chip_[0]);
        if (vbus <= 0 || vbat <= 0) {
            vbusStatus_ = VbusHigh;
            return;
        }
        const int diff = vbus - vbat * 2;
        if (diff < kVbusLowMv) vbusStatus_ = VbusLow;
        else if (diff > kVbusHighMv) vbusStatus_ = VbusHigh;
        else if (vbus < kNormalVbusMinMv || vbat < kNormalVbatMinMv) vbusStatus_ = VbusHigh;
        else vbusStatus_ = VbusNormal;
    }
    void handleIsVbusOk() {
        vbusVbattDetect();
        if (!allowSent_ || (vbusStatus_ == VbusNormal && !deliver_)) vbusStatus_ = VbusHigh;
        switch (vbusStatus_) {
        case VbusHigh: writeMesgMask(kTx0Bit4, tx_[0], 1); break;
        case VbusNormal:
            writeMesgMask(kTx0Bit4, tx_[0], 1);
            writeMesgMask(kTx0Bit5, tx_[0], 1);
            writeMesgMask(kTx0Bit3, tx_[0], 0);
            break;
        default: writeMesgMask(kTx0Bit5, tx_[0], 1); break;
        }
        // CHG_EN is a single write here; the profile was applied at arm time.
        if (vbusStatus_ == VbusNormal && deliver_ && hwProfileSet_ && !cpEnabled_) {
            if (write8(chip_[0], sc8547a::kModeWatchdog, sc8547a::kSvoocWatchdog) || setChgEnable(chip_[0], true)) return;
            cpEnabled_ = true;
        }
    }
    // The 7-bit current code, most significant bit first.
    void handleAskCurrentLevel() {
        const uint8_t cur = deliver_ ? uint8_t(currCode_) : 0;
        writeMesgMask(kTx0Bit3, tx_[0], (cur >> 6) & 1);
        writeMesgMask(kTx0Bit4, tx_[0], (cur >> 5) & 1);
        writeMesgMask(kTx0Bit5, tx_[0], (cur >> 4) & 1);
        writeMesgMask(kTx0Bit6, tx_[0], (cur >> 3) & 1);
        writeMesgMask(kTx0Bit7, tx_[0], (cur >> 2) & 1);
        writeMesgMask(kTx1Bit0, tx_[1], (cur >> 1) & 1);
        writeMesgMask(kTx1Bit1, tx_[1], cur & 1);
    }
    // A missed reply shows on a later interrupt; a good TX write alone proves nothing.
    void requestMissed() {
        missedAsks++;
        requestPending_ = false;   // a missed replacement did not supersede the last confirmed ASK
        retryCurrent_ = true;
        changePolls_ = 0;
        adjustFailures_++;
    }
    // During delivery an all-ones reply asks the adapter to poll ASK_CURRENT_LEVEL again, five times per change.
    void handleGetBattVol() {
        if (cpEnabled_ && deliver_ && (retryCurrent_ || currCode_ != serialRequest_)) {
            if (notifiedCode_ != currCode_) {
                notifiedCode_ = uint8_t(currCode_);
                changePolls_ = 0;
            }
            if (changePolls_ <= kChangeCurPolls) changePolls_++;
            if (changePolls_ <= kChangeCurPolls && adjustFailures_ <= 3) {
                writeMesgMask(kTx0Bit3To7, tx_[0], 0x1f);
                writeMesgMask(kTx1Bit0To1, tx_[1], 3);
                return;
            }
        }
        int vbat = cpEnabled_ && adapterVbatMv_ > 0 ? adapterVbatMv_ : getVbat(chip_[0]);
        if (vbat < 0) vbat = kVbattBase;
        const uint8_t v = vbat < kVbattBase ? 0 :
            uint8_t(((vbat > kVbattMax ? kVbattMax : vbat) - kVbattBase) / kVbattDiv);
        writeMesgMask(kTx0Bit3To7, tx_[0], uint8_t(((v >> 6) & 1) | ((v >> 5) & 1) << 1 | ((v >> 4) & 1) << 2 |
                                                     ((v >> 3) & 1) << 3 | ((v >> 2) & 1) << 4));
        writeMesgMask(kTx1Bit0To1, tx_[1], uint8_t(((v >> 1) & 1) | (v & 1) << 1));
    }
    // Whether the received command was one we answer; the TX completion has its own status.
    bool replyAdapterMesg() {
        bool valid = true;
        writeMesgMask(kTx0Bit3To7, tx_[0], 0);
        writeMesgMask(kTx1Bit0To1, tx_[1], 0);
        writeMesgMask(kInvertHeadMask, tx_[0], voocHead_);
        // Multi-frame commands keep their own command; others take the new one.
        if (askCmd_ != kAdapterCheckCommu && askCmd_ != kAskBattSysProcess && askCmd_ != kTellModelProcess)
            askCmd_ = mesg_;
        const uint8_t cmd = askCmd_;
        switch (cmd) {
        case kAskFastchgOrNot: handleAskFastchgOrNot(); break;
        case kIdentification: handleIdentification(); break;
        case kAdapterCheckCommu: handleCheckCommu(); break;
        case kTellModel: handleTellModel(); break;
        case kTellModelProcess: handleTellModelProcess(); break;
        case kAskBatModel: handleAskBatModel(); break;
        case kAskBattSysProcess: handleAskBattSysProcess(); break;
        case kIsVbusOk: handleIsVbusOk(); break;
        case kAskCurrentLevel: handleAskCurrentLevel(); break;
        case kGetBattVol: handleGetBattVol(); break;
        case kTellUsbBad:
        case kAskApStatus: break;   // the vendor replies with the empty payload
        default: valid = false; break;
        }
        if (checkCommuCount_) checkCommuCount_--;
        else if (modelCount_) modelCount_--;
        else if (askBattSys_) askBattSys_--;
        convertTx(moveHead_);
        moveHead_ = false;
        const uint16_t reply = uint16_t(tx_[0] << 8 | tx_[1]);
        if (cmd == kAskCurrentLevel) askedCurrent_ = deliver_;
        // REG31 stays ready for the next voltage poll even if this reply misses its slot.
        if (write16(chip_[0], sc8547a::kTxBuffer, reply) ||
            (cmd == kGetBattVol && write16(chip_[0], sc8547a::kPredata, reply))) {
            txErrors++;
            if (cmd == kAskCurrentLevel) requestMissed();
            return valid;
        }
        if (cmd == kAskBattSysProcess && curveSent_ && !buckReady_) recheck_ = true;   // erhai_charge_try_recheck
        if (cmd == kAskFastchgOrNot && enable_ && curveSent_ && buckReady_) {
            allowSent_ = true;
            write16(chip_[0], sc8547a::kPredata, kIsVbusOkPredataSvooc);
        }
        if (cmd == kAskCurrentLevel) {
            pendingRequest_ = deliver_ ? uint8_t(currCode_) : 0;
            requestPending_ = true;
        }
        return valid;
    }
    bool serialTimedOut(uint64_t t) const {
        return state_ == Deliver && frameSeen_ && t >= lastFrameMs_ + kCommuTimeoutMs;
    }
    // One frame. Returns true when the interrupt was a frame or a TX completion.
    bool voocphyIsr(uint64_t arrived) {
        uint16_t word;
        if (read16(chip_[0], sc8547a::kRxBuffer, &word)) return false;
        rx_ = uint8_t(word & 0xff);
        flag_ = uint8_t(word >> 8);
        if (flag_ & kTxDataWrFail) {
            txErrors++;
            if (requestPending_ || preAskCmd_ == kAskCurrentLevel) {
                requestMissed();
                preAskCmd_ = kUnknownCmd;
            }
        } else if (requestPending_ && (flag_ & (kTxDataDone | kRxDataDone))) {
            if (serialRequest_ != pendingRequest_) aboveRequestCount_ = 0;
            if (!firstRequest_ && pendingRequest_) firstRequest_ = pendingRequest_;
            serialRequest_ = pendingRequest_;
            requestPending_ = retryCurrent_ = false;
            adjustFailures_ = changePolls_ = 0;
        }
        if (!(flag_ & kRxDataDone)) return flag_ & (kTxDataDone | kTxDataWrFail);
        if (serialTimedOut(arrived)) {
            // The monitor checks latched OCP/OVP and CV before rearming.
            attachScheduled_ = true;
            attachAt_ = now_;
            immediate_ = true;
            return true;
        }
        if (getMesgFromAdapter()) {
            rxErrors++;
            return false;
        }
        const bool valid = replyAdapterMesg();
        if (askCmd_ == kTellUsbBad) {
            // The peer has withdrawn permission even if our reply missed.
            autoFinish("adapter-reported-bad-connection");
            return true;
        }
        if (valid) {
            if (adapter_ == Svooc) responded_ = true;
            // A combined RX and WR_FAIL interrupt still needs its normal reply.
            if (requestPending_ && (flag_ & kTxDataWrFail)) requestMissed();
            frameSeen_ = true;
            lastFrameMs_ = arrived;
            // The stock 100 ms per-leg check, after replying.
            if (cpEnabled_ && now_ >= nextLegCheck_) {
                const int master = getIbus(chip_[0]);
                checkLegCurrent(master, getIbus(chip_[1]));
            }
            if (gaugeReading_ && cpEnabled_ && now_ >= fedAt_ + kAttachPollMs) {
                if (serialFeed()) {
                    autoReservo("watchdog-feed-io");
                    return true;
                }
                const int master = getIbus(chip_[0]), slave = getIbus(chip_[1]);
                if (master < 0 || slave < 0) {
                    autoReservo("pump-adc-io");
                    return true;
                }
            }
        }
        preAskCmd_ = askCmd_ == kAskCurrentLevel && !requestPending_ ? uint8_t(kUnknownCmd) : askCmd_;
        return true;
    }

    // ---- adapter and curve ----

    // SUPERVOOC model ids and rated watts (OnePlusOSS sm8750 cc463675855a, oplus_chg_vooc.c adapter_id_table), as
    // a 100 mA bus current code at 11 V.
    static unsigned adapterCap(uint8_t model) {
        static const struct { uint8_t first, last, watts; } ratings[] = {
            {0x11, 0x12, 50}, {0x14, 0x14, 65}, {0x1a, 0x1b, 33}, {0x1c, 0x1c, 45}, {0x1d, 0x1e, 44},
            {0x21, 0x21, 50}, {0x22, 0x22, 44}, {0x23, 0x23, 50}, {0x24, 0x27, 55}, {0x28, 0x28, 65},
            {0x2a, 0x2a, 65}, {0x2b, 0x2b, 66}, {0x2c, 0x2e, 67}, {0x31, 0x31, 50}, {0x32, 0x32, 120},
            {0x33, 0x33, 50}, {0x35, 0x35, 65}, {0x36, 0x36, 66}, {0x37, 0x3a, 88}, {0x3b, 0x3e, 100},
            {0x47, 0x48, 120}, {0x49, 0x4a, 33}, {0x4b, 0x4e, 80}, {0x51, 0x51, 125}, {0x61, 0x61, 33},
            {0x62, 0x62, 50}, {0x63, 0x63, 65}, {0x64, 0x64, 66}, {0x65, 0x65, 80}, {0x66, 0x66, 65},
            {0x67, 0x68, 125}, {0x69, 0x6a, 100}, {0x6b, 0x6b, 120}, {0x6c, 0x6d, 67}, {0x6e, 0x6e, 65},
        };
        for (const auto &r : ratings)
            if (model >= r.first && model <= r.last) return r.watts >= 67 ? kCodeCeiling : r.watts * 10u / 11u;
        return 0;
    }
    // oplus_chg_vooc temperature ranges: hysteresis only on the reverse transition, kept across a re-arm.
    int curveTemperature(int temp, int soc, bool entering) {
        static const int bounds[6] = {50, 120, 160, 210, 350, 440};
        auto reset = [&] { for (unsigned i = 0; i < 6; i++) curveTempBounds_[i] = bounds[i]; };
        unsigned region;
        if (!curveTempBounds_[0]) reset();
        for (region = 0; region < 6; region++)
            if ((entering ? temp : curveTemp_) < (entering ? curveTempBounds_[region] : bounds[region])) break;
        const unsigned previous = region;
        int low = region ? curveTempBounds_[region - 1] : 0;
        int high = region < 6 ? curveTempBounds_[region] : 510;
        if (!entering && temp > high && region < 6) {
            // NORMAL_LOW and high-SOC LITTLE_COOL keep the other dynamic boundaries.
            if (region < 2 || region == 5 || (region < 4 && soc <= 90)) reset();
            const int margin = region == 2 && soc <= 90 ? kTempRangeHigh : kTempRangeHyst;
            curveTempBounds_[region] = bounds[region] - margin;
            region++;
        } else if (!entering && temp < low && region) {
            reset();
            region--;
            curveTempBounds_[region] = bounds[region] + kTempRangeHyst;
        }
        if (!entering && region == previous) return curveTemp_;
        low = region ? bounds[region - 1] : 0;
        high = region < 6 ? bounds[region] - 1 : 509;
        return imin(imax(temp, low), high);
    }
    // Below 90 % the low-temperature transitions renegotiate; crossing warm renegotiates at any SOC.
    static bool newTemperatureSession(int old, int next, int soc) {
        if (next == old || next < 0 || next >= 510) return false;
        if ((old < 440) != (next < 440)) return true;
        if (soc > 90) return false;
        if (next < old) return old >= 120 && next < 120;
        return (old < 120 && next >= 120) || (old < 160 && next >= 160) || (old < 210 && next >= 210);
    }
    // The SOC/temperature table is chosen once per handshake; rows descend after four 500 ms observations.
    bool autoUpdateCurve(int soc, int temp, int mv, int ibus, bool entering) {
        using namespace erhaipower::envelope;
        curveSampled_ = false;
        if (entering || !curve_) curveEntrySoc_ = soc;
        const Curve *raw = select(curveEntrySoc_, temp);
        curveTemp_ = curveTemperature(temp, soc, entering || !curve_);
        if (entering || !curve_) curveEntryTemp_ = curveTemp_;
        // current_max follows the handshake's curve; temperature votes must not replace it.
        const Curve *curve = select(curveEntrySoc_, curveEntryTemp_);
        const Curve *thermal = select(curveEntrySoc_, curveTemp_);
        if (!raw || !curve || !thermal || mv <= kCellMinValidMv ||
            (entering && mv >= imin(cellCv(temp), cellCv(curveTemp_))))
            return false;
        const bool newTable = entering || !curve_ || curve_->steps != curve->steps;
        if (newTable) {
            curve_ = curve;
            curveIdx_ = start(curve, mv);
            stepCount_ = 0;
            curveFullCount_ = 0;
            curveNextSample_ = now_ + kCurveSampleMs;
            lcf_.start(temp, now_);
        } else if (now_ >= curveNextSample_) {
            curveSampled_ = true;
            curveNextSample_ = now_ + kCurveSampleMs;
            const Step &step = curve->steps[curveIdx_];
            if (!step.last && mv > step.mv && ibus < step.ma + 1000) {
                if (++stepCount_ >= kStepDebounce) {
                    curveIdx_++;
                    stepCount_ = 0;
                }
            } else {
                stepCount_ = 0;
            }
        }
        unsigned limit = curve->steps[curveIdx_].ma;
        curveMa_ = entering ? limit : umin(curveMa_, limit);
        thermalMa_ = thermal->steps != curve->steps ? thermal->steps[start(thermal, mv)].ma : curve->steps[0].ma;
        if (raw->steps != curve->steps) thermalMa_ = umin(thermalMa_, raw->steps[start(raw, mv)].ma);
        limit = umin(umin(curveMa_, thermalMa_) / 100, adapterCap_);
        // A source can keep the first ASK_CURRENT as the session ceiling.
        if (firstRequest_ && !entering) limit = umin(limit, firstRequest_);
        currCode_ = limit;
        return true;
    }

    // ---- session control ----

    void serialClearSample() {
        frameSeen_ = false;
        rx_ = flag_ = 0;
        masterEnabled_ = slaveEnabled_ = serialReg06_ = -1;
        firstRequest_ = serialRequest_ = pendingRequest_ = 0;
        requestPending_ = askedCurrent_ = retryCurrent_ = false;
        adjustFailures_ = aboveRequestCount_ = 0;
        nextCurrentSample_ = now_;
    }
    void serialEnd(const char *why) {
        lastExit = why;
        exits++;
        // The source's own reset ended it: the last VBUS reading had gone.
        sourceLost_ = lastVbusMv_ >= 0 && lastVbusMv_ < kNormalVbusMinMv;
        serialRequest_ = 0;
        requestPending_ = false;
        masterEnabled_ = slaveEnabled_ = quiesced_ ? 0 : -1;
    }
    void voocResetState() {
        adapter_ = AdapterUnknown;
        checkOk_ = randStart_ = false;
        askCmd_ = preAskCmd_ = kUnknownCmd;
        askCheckCount_ = 3;
        checkCommuCount_ = modelCount_ = 0;
        modelReceived_ = false;
        adapterCap_ = 0;
        askBattSys_ = 0;
        curveSent_ = allowSent_ = buckReady_ = false;
        voocHead_ = kSvoocInvertHead;
        sawAny_ = false;
        cpEnabled_ = false;
        serialClearSample();
        notifiedCode_ = changePolls_ = 0;
        adapterVbatMv_ = 0;
        chip_[0].ucpArmed = false;
        lowIbusCount_ = 0;
        loadSeen_ = false;
        slaveCheckPending_ = slaveTrouble_ = false;
        legOverCount_ = 0;
        nextLegCheck_ = now_;
        hwProfileSet_ = false;
        vbusStatus_ = VbusLow;
    }
    // D+/D- to the pump, then arm the PHY (sc8547_vooc_arm_hw).
    void voocArmHw() {
        Chip &m = chip_[0];
        quiesced_ = false;
        voocResetState();
        int ret = hw_.routeDpdm(hw_.ctx, true);
        if (!ret) ret = initVooc();
        if (!ret) ret = svoocHwSetting();
        if (!ret) ret = slaveHwSetting();
        if (!ret) ret = write8(m, sc8547a::kVoocCtrl, 0x81);
        if (ret) {
            resetVoocphy(m);
            slaveReset();
            hw_.routeDpdm(hw_.ctx, false);
            state_ = Declined;
            serialEnd("phy-arm-failed");
            return;
        }
        hwProfileSet_ = true;
    }
    void finishStop() {
        if (serialOff()) return;
        resetVoocphy(chip_[0]);
        hw_.routeDpdm(hw_.ctx, false);
    }
    // Not SUPERVOOC or a failed precondition: back to the normal charge route.
    void autoDecline(const char *why) {
        slaveReset();
        resetVoocphy(chip_[0]);
        hw_.routeDpdm(hw_.ctx, false);
        setAdcEnable(chip_[0], true);
        enable_ = deliver_ = cpEnabled_ = hwProfileSet_ = false;
        state_ = Declined;
        serialEnd(why);
    }
    // End delivery. Without a confirmed stop the PHY and D+/D- wait for the fence end (finishStop) or the close.
    void autoFinish(const char *why) {
        finishStop();
        enable_ = deliver_ = cpEnabled_ = hwProfileSet_ = false;
        state_ = Done;
        serialEnd(why);
    }
    // An adapter drops its VOOC link now and then: stop both legs, re-arm and handshake again. Quick collapses
    // without a sustained load exhaust the budget.
    void autoReservo(const char *why) {
        if (protection_ || takeFaults() > 0) {
            protection_ = true;
            autoFinish("hw-ovp-ocp");
            return;
        }
        lastRetry = why;
        if (serialOff()) {
            autoFinish("pump-stop-pending");
            return;
        }
        if (reservoCount_ >= kReservoMax) {
            autoFinish("retry-exhausted");
            return;
        }
        reservoCount_++;
        identRetries_ = 0;   // this recovery owns a fresh set of identify windows
        rehandshakes++;
        enable_ = deliver_ = false;
        voocArmHw();
        if (state_ == Declined) return;
        state_ = Identify;
        identifyDeadline_ = now_ + kIdentifyMs;
    }
    // A slow adapter: re-arm the identify window while it shows VOOC signs.
    bool autoIdentifyRetry(const Input &in) {
        if (identRetries_ >= kIdentifyRetries) return false;
        // Consult the charger firmware only for an as-yet unidentified, silent source.
        if (!responded_ && !sawAny_ &&
            ((in.fastChgType >= 0 && (in.fastChgType & 0x7f) >= kFastChgSvoocMin) || in.realType == kVoocRealType))
            responded_ = true;
        if (!responded_ && !sawAny_) return false;
        identRetries_++;
        voocArmHw();
        if (state_ == Declined) return false;
        state_ = Identify;
        identifyDeadline_ = now_ + kIdentifyMs;
        return true;
    }
    void autoIdentifyTick(const Input &in, int gret, int soc, int temp, int cellMv) {
        if (!checkOk_ || !modelReceived_) {
            if (now_ < identifyDeadline_) return;
            if (autoIdentifyRetry(in)) return;
            autoDecline("no-vooc-response");
            return;
        }
        adapterCap_ = adapterCap(modelVer_);
        if (adapter_ != Svooc || !adapterCap_) {
            autoDecline("unsupported-model");
            return;
        }
        if (gret) {
            autoDecline("gauge-unavailable");
            return;
        }
        // The domestic PHY's curve input is the pump's REG1B, not the gauge.
        const int cpMv = getVbat(chip_[0]);
        if (cellMv <= kCellMinValidMv || cpMv <= 0 || !autoUpdateCurve(soc, temp, cpMv, 0, true)) {
            autoDecline("outside-cell-curve");
            return;
        }
        if (!hwProfileSet_) {
            svoocHwSetting();
            hwProfileSet_ = true;
        }
        enable_ = deliver_ = true;
        state_ = Deliver;
        if (curveSent_) {
            allowDeadline_ = now_ + kIdentifyMs;
            recheck_ = true;   // erhai_charge_recheck
        }
    }
    int serialArmUcp(Chip &c) {
        if (c.ucpArmed) return 0;
        int ret = updateBits(c, sc8547a::kIbusOcpUcp, 0x80, 0);
        if (!ret) ret = updateBits(c, sc8547a::kSoftStart, 0xe0, 7 << 5);   // 81920 ms
        if (!ret) c.ucpArmed = true;
        return ret;
    }
    // IBUS_CHECK: three 100 ms samples over the per-leg limit cap the code at 30.
    void checkLegCurrent(int master, int slave) {
        if (master < 0 || slave < 0 || now_ < nextLegCheck_) return;
        nextLegCheck_ = now_ + 100;
        if (master <= kLegLimitMa && slave <= kLegLimitMa) {
            legOverCount_ = 0;
            return;
        }
        if (++legOverCount_ == 3) {
            curveMa_ = umin(curveMa_, 3000);
            currCode_ = umin(currCode_, 30);
        }
    }
    // copycat_vooc_support: half the charge current against the confirmed request, once a second.
    bool currentInRange(int ibat) {
        const int busMa = ibat / 2;
        if (now_ < nextCurrentSample_) return true;
        nextCurrentSample_ = now_ + 1000;
        if (!cpEnabled_ || !serialRequest_ || busMa <= 1500 || busMa <= int(serialRequest_ * 100 + kRequestMarginMa)) {
            aboveRequestCount_ = 0;
            return true;
        }
        // The vendor count starts at ten, prompts at three remaining and exits on the next one with none left.
        if (++aboveRequestCount_ == kOverRequestSamples - 3) {
            retryCurrent_ = true;
            changePolls_ = 0;
            adjustFailures_ = 0;
        }
        return aboveRequestCount_ < 2 * kOverRequestSamples - 2;
    }
    // curr_event_handle: four low observations a second apart.
    bool slaveShouldDrop(int totalMa) {
        if (totalMa >= kSlaveDisengageMa) {
            slaveLowCount_ = 0;
            return false;
        }
        if (now_ < slaveNextSample_) return false;
        slaveNextSample_ = now_ + 1000;
        if (slaveLowCount_++ < 3) return false;
        slaveLowCount_ = 0;
        return true;
    }

    // sc8547_attach_work.
    void attachWork(const Input &in) {
        attachScheduled_ = false;
        if (!started_) return;
        if (serialFeed()) autoReservo("watchdog-feed-io");
        else attachTick(in);
        if (state_ == Identify || state_ == Deliver) {
            attachScheduled_ = true;
            attachAt_ = now_ + kAttachPollMs;
        }
    }
    void attachTick(const Input &in) {
        int gsoc = -1, gtemp = 0, gvbat = -1, ibat = 0, gret = kENODATA;
        // Linux reads the gauge afresh on this tick (L2855-2866); an older reading counts as a failed read.
        if ((state_ == Deliver || (armed_ && state_ == Identify && checkOk_ && modelReceived_)) && in.gauge.known &&
            in.gauge.ageMs <= kGaugeMaxAgeMs) {
            gret = 0;
            gsoc = in.gauge.soc;
            gtemp = in.gauge.temp;
            gvbat = in.gauge.mv;
            ibat = in.gauge.ma;
        }
        const int vbus = getVbus(chip_[0]);
        if (!armed_) {
            voocArmHw();
            armed_ = true;
            identifyDeadline_ = now_ + kIdentifyMs;
        }
        if (armed_ && state_ == Identify) autoIdentifyTick(in, gret, gsoc, gtemp, gvbat);
        if (state_ == Deliver) deliverTick(in, gret, gsoc, gtemp, gvbat, ibat, vbus);
    }
    // The delivery backstop: feed, hard-stop on a fault or over-limit reading, judge full, keep the pair sharing.
    void deliverTick(const Input &in, int gret, int gsoc, int gtemp, int gvbat, int ibat, int vbus) {
        using erhaipower::envelope::cellCv;
        Chip &m = chip_[0], &s = chip_[1];
        const int cpbat = getVbat(m);   // cell plus the delivery IR drop
        const int cibus = getIbus(m);
        const int previousTemp = curveTemp_;
        // Under dual pumps REG13 is only the primary's half of the bus.
        const int slaveMa = getIbus(s);
        const int cibusTotal = cibus + slaveMa;
        const int margin = vbus - 2 * cpbat;
        uint8_t r6 = 0, r7 = 0;
        const int faults = takeFaults();
        const int vsys = getOutputMv(m, sc8547a::kVsys);

        serialReg06_ = read8(m, sc8547a::kConverterStatus, &r6) ? -1 : r6;
        slaveEnabled_ = slaveEnabled();
        masterEnabled_ = read8(m, sc8547a::kChgCtrl, &r7) ? -1 : !!(r7 & sc8547a::kChgEn);
        if (cpbat > 0 && vsys > 0 && vbus > 0 && cibus >= 0 && slaveMa >= 0)
            adapterVbatMv_ = vbus / 2 - (vsys - cpbat) / 4 - cibusTotal * 75 / 1000;
        else
            adapterVbatMv_ = 0;

        if (faults > 0) {
            protection_ = true;
            autoFinish("hw-ovp-ocp");
            return;
        }
        if (curveSent_ && !buckReady_ && now_ >= allowDeadline_) {
            autoReservo("buck-still-drawing");
            return;
        }
        if (cpEnabled_) checkLegCurrent(cibus, slaveMa);
        if (cpbat >= kCpOvpCeilingMv || cibusTotal >= kIbusAbortMa || (!gret && ibat > kBatteryAbortMa)) adcOverCount_++;
        else adcOverCount_ = 0;
        if (faults < 0 || adcOverCount_ > 1) {
            autoFinish("adc-limit-or-io");
            return;
        }
        if (gret || gvbat <= kCellMinValidMv || cpbat <= 0 || vbus <= 0 || cibus < 0 || slaveMa < 0 ||
            (!gret && gvbat >= kCellOvpMv) || !autoUpdateCurve(gsoc, gtemp, cpbat, cibusTotal, false)) {
            if (!gret && gtemp >= 0 && gtemp < 510 && gvbat >= kCellOvpMv) {
                tail_ = true;   // erhai_charge_tail_complete
                autoFinish("buck-tail");
            } else {
                autoFinish("cell-envelope-or-adc");
            }
            return;
        }
        // Six 500 ms observations of the pump's Vbat over CV, or the low-current full.
        const int fullMv = imin(cellCv(curveEntryTemp_), imin(cellCv(gtemp), cellCv(curveTemp_)));
        if (cpEnabled_ && curveSampled_) curveFullCount_ = cpbat > fullMv ? curveFullCount_ + 1 : 0;
        const bool lowFull = cpEnabled_ && lcf_.update(gtemp, gvbat, ibat, now_);
        if (curveFullCount_ > 5 || lowFull) {
            tail_ = true;   // erhai_charge_tail_complete
            autoFinish(lowFull ? "low-current-full" : "cp-voltage-full");
            return;
        }
        if (newTemperatureSession(previousTemp, curveTemp_, gsoc)) {
            autoReservo("temperature-range");
            return;
        }
        if (firstRequest_ && umin(umin(curveMa_, thermalMa_) / 100, adapterCap_) > firstRequest_) {
            autoReservo("temperature-ceiling");
            return;
        }
        // A pending interrupt may be a frame that arrived before the deadline.
        if (serialTimedOut(now_) && !(in.irqPendingSinceMs && !serialTimedOut(in.irqPendingSinceMs))) {
            autoReservo("frame-timeout");
            return;
        }
        if (adcOverCount_) {
            currCode_ = unsigned(imax(1, int(currCode_) - 1));
            curveMa_ = umin(curveMa_, currCode_ * 100);
        }
        if (!currentInRange(ibat)) {
            autoReservo("above-request");
            return;
        }
        if (cibusTotal >= kLowIbusMa && !aboveRequestCount_ && serialRequest_) {
            lowIbusCount_ = 0;
            if (!loadSeen_) {
                loadSince_ = now_;
                loadSeen_ = true;
            }
            if (now_ >= loadSince_ + kSustainedMs) reservoCount_ = 0;
        } else {
            loadSeen_ = false;
            if (!askedCurrent_ || cibusTotal >= kLowIbusMa) {
                lowIbusCount_ = 0;
            } else if (++lowIbusCount_ >= unsigned(kStepDebounce)) {
                autoReservo("no-load");
                return;
            }
        }
        if (!cpEnabled_) return;
        if (masterEnabled_ < 0 || slaveEnabled_ < 0 || serialReg06_ < 0) {
            autoReservo("pump-status-io");
            return;
        }
        if (vbusStatus_ == VbusNormal && cibusTotal > kUcpArmMa &&
            (serialArmUcp(m) || (slaveMa > kUcpArmMa && serialArmUcp(s)))) {
            autoReservo("ucp-restore-io");
            return;
        }
        if (!(r7 & sc8547a::kChgEn)) {
            // CHG_EN cleared itself: recover inside a healthy margin, otherwise stop clean.
            if (margin >= kRestartMarginMv && margin <= kRestartMarginCeilMv) {
                if (write8(m, sc8547a::kModeWatchdog, sc8547a::kSvoocWatchdog) || setChgEnable(m, true))
                    autoReservo("pump-enable-io");
            } else {
                autoReservo("converter-window");
            }
            return;
        }
        const bool slaveOn = slaveEnabled_ > 0;
        uint8_t switching;
        // Enable, switching, minimum load and pair deviation after 300 ms, for up to 60 more 50 ms slots.
        if (slaveCheckPending_ && now_ >= slaveOnSince_ + 300) {
            if (slaveOn && slaveMa >= 500 && imax(cibus - slaveMa, slaveMa - cibus) <= 1000 &&
                !read8(s, sc8547a::kConverterStatus, &switching) && (switching & 4))
                slaveCheckPending_ = false;
            else if (now_ >= slaveOnSince_ + 300 + 60 * 50)
                slaveTrouble_ = true;
        }
        if (!slaveOn && !slaveCheckPending_ && !slaveTrouble_ && vbusStatus_ == VbusNormal && cibus > kSlaveEngageMa) {
            if (slaveCpEnable(true)) {
                slaveTrouble_ = true;
            } else {
                slaveCheckPending_ = true;
                slaveOnSince_ = now_;
                slaveNextSample_ = now_ + 1000;
                slaveLowCount_ = 0;
            }
        }
        if (slaveTrouble_) {
            curveMa_ = umin(curveMa_, 3000);
            currCode_ = umin(currCode_, 30);
            slaveCheckPending_ = false;
            if (slaveOn && slaveCpEnable(false)) autoReservo("slave-stop-io");
        } else if (slaveOn && !slaveCheckPending_ && slaveShouldDrop(cibusTotal)) {
            if (slaveCpEnable(false)) autoReservo("slave-stop-io");
        }
    }

    // ---- connector temperature (sc8547_btb_*) ----

    // Clipped table endpoints are open or short circuits.
    int btbRead(unsigned which, int *mc) {
        const int ret = hw_.connectorTemp(hw_.ctx, which, mc);
        if (ret < 0) return ret;
        return *mc <= -40960 || *mc >= 130048 ? kERANGE : 0;
    }
    // 80 C on either connector: three entry checks 10 ms apart, ten hot samples 800 ms apart while admitted, then
    // a recheck every 10 s. A bad conversion withdraws permission at once.
    unsigned btbSample(int batteryErr, int batteryMc, int usbErr, int usbMc) {
        btb_.valid = !batteryErr && !usbErr;
        if (!btb_.valid) {
            btb_.admitted = false;
            btb_.hotCount = 0;
            return btb_.tripped ? kBtbTripMs : kBtbRunMs;
        }
        const bool hot = batteryMc >= kBtbHotMc || usbMc >= kBtbHotMc;
        if (!hot) {
            btb_.hotCount = 0;
            btb_.tripped = false;
            btb_.admitted = true;
            return kBtbRunMs;
        }
        if (btb_.tripped) return kBtbTripMs;
        if (++btb_.hotCount >= (btb_.admitted ? 10u : 3u)) {
            btb_.tripped = true;
            btb_.admitted = false;
            return kBtbTripMs;
        }
        return btb_.admitted ? kBtbRunMs : kBtbEntryMs;
    }
    void btbWork() {
        const uint64_t started = now_;
        int battery = 0, usb = 0;
        const int batteryErr = btbRead(0, &battery);
        const int usbErr = btbRead(1, &usb);
        const bool allowed = btbAllows(), tripped = btb_.tripped;
        const unsigned delay = btbSample(batteryErr, battery, usbErr, usb);
        const bool changed = allowed != btbAllows() || tripped != btb_.tripped;
        if (!btbAllows() && started_ && (state_ == Identify || state_ == Deliver))
            autoFinish(btb_.tripped ? "connector-hot" : "connector-adc");
        btb_.due = started + delay;
        if (changed) recheck_ = true;
    }
    // Invalidate before unplug or sleep; a thermal trip is kept across sleep.
    void btbOffline() {
        btb_.online = btb_.valid = btb_.admitted = false;
        btb_.hotCount = 0;
    }
};
}  // namespace erhaipump
