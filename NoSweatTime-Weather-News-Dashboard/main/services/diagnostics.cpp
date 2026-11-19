#include "app_model.hpp"
#include "cJSON.h"
#include "foundation.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <cstdio>
#include <cstring>
namespace app {
void diagnostics_task(void *) {
    setvbuf(stdin, nullptr, _IONBF, 0);
    char line[300];
    size_t used = 0;
    bool overflow = false;
    while (true) {
        int ch = getchar();
        if (ch == EOF) {
            clearerr(stdin);
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        if (ch == '\r')
            continue;
        if (ch != '\n') {
            if (used < sizeof(line) - 1)
                line[used++] = static_cast<char>(ch);
            else
                overflow = true;
            continue;
        }
        line[used] = 0;
        used = 0;
        if (overflow) {
            overflow = false;
            memset(line, 0, sizeof(line));
            printf("Command too long\n");
            continue;
        }
        if (strncmp(line, "wifi ", 5) == 0) {
            cJSON *json = cJSON_Parse(line + 5);
            auto *ssid = cJSON_GetObjectItemCaseSensitive(json, "ssid");
            auto *password = cJSON_GetObjectItemCaseSensitive(json, "password");
            bool ok = false;
            if (cJSON_IsString(ssid) && cJSON_IsString(password) && strlen(ssid->valuestring) <= 32 &&
                strlen(password->valuestring) <= 64) {
                auto config = settings();
                snprintf(config.ssid, sizeof(config.ssid), "%s", ssid->valuestring);
                snprintf(config.password, sizeof(config.password), "%s", password->valuestring);
                ok = save_settings(config);
            }
            cJSON_Delete(json);
            memset(line, 0, sizeof(line));
            printf("Wi-Fi configuration %s\n", ok ? "queued" : "rejected");
        } else if (strcmp(line, "status") == 0) {
            auto s = snapshot();
            auto h = foundation::snapshot();
            auto n = news_snapshot();
            auto w = weather_snapshot();
            printf("STATUS uptime=%lu internal=%lu min=%lu psram=%lu wifi=%d ip=%s rssi=%d clock=%d ntp=%d "
                   "imu=%d samples=%lu ax=%.4f ay=%.4f az=%.4f power=%d volts=%.4f amps=%.5f audio=%d "
                   "rms=%.5f camera=%d frames=%lu sd=%d rows=%lu news=%u weather=%d battery=%d charging=%d "
                   "low=%d\n",
                   (unsigned long)h.uptime_seconds, (unsigned long)h.free_internal,
                   (unsigned long)h.minimum_internal, (unsigned long)h.free_psram, s.connected, s.ip, s.rssi,
                   s.clock_valid, s.ntp_synced, s.imu_valid, (unsigned long)s.motion_samples,
                   s.acceleration[0], s.acceleration[1], s.acceleration[2], s.power_valid, s.bus_voltage,
                   s.current, s.audio_valid, s.audio_rms, s.camera_valid, (unsigned long)s.camera_frames,
                   s.sd_mounted, (unsigned long)s.logged_rows, unsigned(n.articles.size()), w.valid,
                   s.battery_level, s.charge_state == ChargeState::Charging, s.battery_low);
            printf("DETAIL network=%s | audio=%s | camera=%s | storage=%s | news=%s | weather=%s\n",
                   s.network, s.audio_status, s.camera_status, s.storage, n.error, w.error);
            printf("POWER %s | BAT_STAT=%d\n", s.power_error, s.charge_led);
        } else {
            const struct {
                const char *name;
                Command value;
            } commands[] = {{"scan", Command::ScanWifi},
                            {"reconnect", Command::Reconnect},
                            {"refresh", Command::Refresh},
                            {"sd", Command::MountSD},
                            {"log", Command::ToggleLog},
                            {"sensors", Command::ScanSensors},
                            {"audio-start", Command::AudioStart},
                            {"audio-stop", Command::AudioStop},
                            {"record", Command::Record},
                            {"tone", Command::Tone},
                            {"camera-start", Command::CameraStart},
                            {"camera-stop", Command::CameraStop},
                            {"capture", Command::Capture}};
            bool found = false;
            for (auto &c : commands)
                if (strcmp(line, c.name) == 0) {
                    command(c.value);
                    found = true;
                    break;
                }
            if (!found && strncmp(line, "send ", 5) == 0) {
                command(Command::SendRS485, line + 5);
                found = true;
            }
            if (!found)
                printf("Commands: status, scan, reconnect, refresh, sd, log, sensors, audio-start, "
                       "audio-stop, record, tone, camera-start, camera-stop, capture, send TEXT\n");
        }
        fflush(stdout);
    }
}
} // namespace app
