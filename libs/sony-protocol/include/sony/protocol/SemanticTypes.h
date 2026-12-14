#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sony::protocol {

enum class ChargeStatus : uint8_t { NotCharging = 0, Charging = 1, Unknown = 2, Charged = 3 };

struct BatteryState {
    std::optional<int> main;
    std::optional<int> left;
    std::optional<int> right;
    std::optional<int> caseBattery;
    bool charging{false};
    // Reported by the earbuds at the last case sync. Never treat it as
    // a live charging indication for either earbud.
    bool caseCharging{false};
    std::optional<bool> leftOnline, rightOnline;
    ChargeStatus leftStatus{ChargeStatus::Unknown};
    ChargeStatus rightStatus{ChargeStatus::Unknown};
    ChargeStatus caseStatus{ChargeStatus::Unknown};
};

enum class NoiseControlMode {
    Off,
    NoiseCancelling,
    Ambient
};

struct NoiseControlState {
    NoiseControlMode mode{NoiseControlMode::Off};
    int ambientLevel{0};
    bool focusOnVoice{false};
};

struct EqualizerState {
    int preset{0};
    int clearBass{0};
    // 5 elements (+ clearBass) on legacy devices; 10 elements, no separate
    // clearBass, on newer devices such as the WH-1000XM6 -- see
    // DeviceCapabilities::tenBandEqualizer.
    std::vector<int> bands{0, 0, 0, 0, 0};
};

} // namespace sony::protocol
