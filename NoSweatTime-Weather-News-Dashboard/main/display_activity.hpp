#pragma once
#include <algorithm>
#include <cstdint>
namespace app {
// Pure policy shared by firmware and host regression tests. Times are monotonic microseconds.
struct DisplayActivity {
    int64_t last = 0;
    uint32_t timeout = UINT32_MAX;
    bool sound = false;
    // motion_seconds > 0 enables gyro wake: the display stays lit for that long after the last
    // detected movement, independently of the touch/sound timeout.
    bool on(int64_t now, uint32_t seconds, bool sound_enabled, bool touched, int64_t last_sound,
            uint32_t motion_seconds = 0, int64_t last_motion = 0) {
        if (timeout != seconds || sound != sound_enabled || touched) {
            last = now;
            timeout = seconds;
            sound = sound_enabled;
        }
        if (sound_enabled)
            last = std::max(last, last_sound);
        if (seconds == 0 || now - last < int64_t(sound_enabled ? 600 : seconds) * 1000000)
            return true;
        return motion_seconds && last_motion > 0 && now - last_motion < int64_t(motion_seconds) * 1000000;
    }
};
// Gyro wake trigger: rotation magnitude in deg/s at or above the threshold.
inline bool motion_detected(const float gyro[3], float threshold_dps) {
    return gyro[0] * gyro[0] + gyro[1] * gyro[1] + gyro[2] * gyro[2] >= threshold_dps * threshold_dps;
}
} // namespace app
