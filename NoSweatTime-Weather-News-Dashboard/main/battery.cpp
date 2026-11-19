// Based on M5Unified's Tab5 voltage-level estimate and +/-10 mA charge-state threshold.
// Copyright (c) 2021 M5Stack. MIT license: docs/licenses/M5Unified.txt.
#include "battery.hpp"
#include <algorithm>
#include <cmath>
namespace app {
int battery_percent(bool valid, float volts) {
    if (!valid || !std::isfinite(volts) || volts < 5.0f || volts > 8.8f)
        return -1;
    // M5Unified: convert the 2S pack to cell mV, then (mV - 3300) * 100 / (4150 - 3350).
    return std::clamp(static_cast<int>((volts * 500.f - 3300.f) * 100.f / 800.f), 0, 100);
}
ChargeState battery_charge_state(bool valid, float amps) {
    if (!valid || !std::isfinite(amps))
        return ChargeState::Unknown;
    return amps > .010f    ? ChargeState::Charging
           : amps < -.010f ? ChargeState::Discharging
                           : ChargeState::Idle;
}
void BatteryMonitor::sample(bool valid, float volts, float amps) {
    const int reading = battery_percent(valid, volts);
    percent = reading;
    const auto next = battery_charge_state(reading >= 0, amps);
    if (next == ChargeState::Unknown) {
        charge = next;
        candidate = next;
        charge_samples = 0;
        low_samples = 0;
        low = false;
        return;
    }
    if (next != candidate) {
        candidate = next;
        charge_samples = 1;
    } else
        ++charge_samples;
    if (charge_samples >= 3)
        charge = candidate;
    if (reading <= 20 && charge != ChargeState::Charging) {
        if (++low_samples >= 3)
            low = true;
    } else {
        low_samples = 0;
        if (reading >= 25 || charge == ChargeState::Charging)
            low = false;
    }
}
} // namespace app
