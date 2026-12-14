#pragma once
#include "SemanticTypes.h"
#include <algorithm>
#include <span>
#include <string_view>

namespace sony::protocol::wf {
// Type 0x09: L level, L charge flag, R level, R charge flag, optional
// thresholds. Type 0x0a: case level, charge flag, optional threshold.
// On firmware 2.0.5 a disconnected earbud reports 00 00 even in a powered case.
inline ChargeStatus chargeStatus(uint8_t v) {
    switch (v) {
        case 0: return ChargeStatus::NotCharging;
        case 1: return ChargeStatus::Charging;
        case 3: return ChargeStatus::Charged;
        default: return ChargeStatus::Unknown;
    }
}
inline const char* chargeName(ChargeStatus s) {
    switch (s) {
        case ChargeStatus::NotCharging: return "notCharging";
        case ChargeStatus::Charging: return "charging";
        case ChargeStatus::Charged: return "charged";
        default: return "unknown";
    }
}
inline std::optional<bool> online(uint8_t v) {
    if (v > 1) return {};
    return v == 1;
}
inline void normalizeEar(std::optional<int>& level, ChargeStatus& status, std::optional<bool> connected) {
    const bool positive = status == ChargeStatus::Charging || status == ChargeStatus::Charged;
    if (level && (*level < 0 || *level > 100)) level.reset();
    if (!positive && (connected == false || (level == 0 && !connected.has_value()))) {
        level.reset();
        status = ChargeStatus::Unknown;
    }
    if (!level && !positive) status = ChargeStatus::Unknown;
}
inline void summarize(BatteryState& b) {
    normalizeEar(b.left, b.leftStatus, b.leftOnline);
    normalizeEar(b.right, b.rightStatus, b.rightOnline);
    auto l = b.leftOnline == false ? std::optional<int>{} : b.left;
    auto r = b.rightOnline == false ? std::optional<int>{} : b.right;
    if (l && r) b.main = std::min(*l, *r);
    else if (l || r) b.main = l ? l : r;
    else if (b.leftOnline == false && b.rightOnline == false) b.main.reset();
    else if (b.main == 0 && b.leftOnline != true && b.rightOnline != true) b.main.reset();
    b.charging = b.leftStatus == ChargeStatus::Charging || b.rightStatus == ChargeStatus::Charging;
    b.caseCharging = b.caseStatus == ChargeStatus::Charging;
}
inline bool readLink(BatteryState& b, std::span<const uint8_t> p) {
    if (p.size() < 4 || (p[0] != 0x13 && p[0] != 0x15) || p[1] != 1) return false;
    b.leftOnline = online(p[2]);
    b.rightOnline = online(p[3]);
    return true;
}
inline bool readLevels(BatteryState& b, std::span<const uint8_t> p) {
    if (p.size() < 4 || (p[0] != 0x23 && p[0] != 0x25)) return false;
    switch (p[1]) {
        case 0:
            if (p[2] > 100) return false;
            b.main = p[2];
            return true;
        case 1: case 9:
            if (p.size() < 6) return false;
            b.left = p[2]; b.right = p[4];
            b.leftStatus = chargeStatus(p[3]); b.rightStatus = chargeStatus(p[5]);
            return true;
        case 2: case 10:
            b.caseBattery.reset();
            if (p[2] > 0 && p[2] <= 100) b.caseBattery = p[2];
            b.caseStatus = b.caseBattery ? chargeStatus(p[3]) : ChargeStatus::Unknown;
            return true;
        default: return false;
    }
}
} // namespace sony::protocol::wf
