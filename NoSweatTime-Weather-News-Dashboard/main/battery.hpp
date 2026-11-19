#pragma once
namespace app {
// Same Tab5 2S voltage estimate and current convention as M5Stack M5Unified.
int battery_percent(bool valid, float pack_volts);
enum class ChargeState { Unknown, Idle, Charging, Discharging };
ChargeState battery_charge_state(bool valid, float charging_amps);
class BatteryMonitor {
  public:
    void sample(bool valid, float volts, float charging_amps);
    int percent = -1;
    ChargeState charge = ChargeState::Unknown;
    bool low = false;

  private:
    ChargeState candidate = ChargeState::Unknown;
    unsigned charge_samples = 0, low_samples = 0;
};
} // namespace app
