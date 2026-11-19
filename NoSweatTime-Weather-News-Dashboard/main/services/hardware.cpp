#include "app_model.hpp"
#include "bmi270.h"
#include "bsp/m5stack_tab5.h"
#include "display_activity.hpp"
#include "driver/uart.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "foundation.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <sys/time.h>
namespace app {
static i2c_master_dev_handle_t rtc = nullptr, ina = nullptr, sht = nullptr, light = nullptr;
static i2c_master_bus_handle_t external_bus = nullptr;
static std::mutex files;
static bool mounted = false;
static esp_err_t charger_init(esp_io_expander_handle_t exp) {
    if (!exp)
        return ESP_ERR_NOT_FOUND;
    // M5Tab5-UserDemo: IOE2 P7=CHG_EN, P5=nCHG_QC_EN (active low).
    // Select QC first, wait 50 ms, then enable charging, as in the official HAL.
    constexpr uint32_t enable = IO_EXPANDER_PIN_NUM_7;
    constexpr uint32_t qc = IO_EXPANDER_PIN_NUM_5;
    constexpr uint32_t controls = enable | qc;
    ESP_RETURN_ON_ERROR(esp_io_expander_set_level(exp, controls, 0), "charger", "Preload controls");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_dir(exp, controls, IO_EXPANDER_OUTPUT), "charger", "Output direction");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_output_mode(exp, controls, IO_EXPANDER_OUTPUT_MODE_PUSH_PULL),
                        "charger", "Drive controls");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_pullupdown(exp, controls, IO_EXPANDER_PULL_NONE),
                        "charger", "Disable control pulls");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_dir(exp, IO_EXPANDER_PIN_NUM_6, IO_EXPANDER_INPUT),
                        "charger", "BAT_STAT input");
    vTaskDelay(pdMS_TO_TICKS(50));
    ESP_RETURN_ON_ERROR(esp_io_expander_set_level(exp, enable, 1), "charger", "Enable charging");
    return ESP_OK;
}
static esp_err_t add_device(i2c_master_bus_handle_t bus, uint8_t address, i2c_master_dev_handle_t &dev) {
    if (i2c_master_probe(bus, address, 100) != ESP_OK)
        return ESP_ERR_NOT_FOUND;
    i2c_device_config_t config{};
    config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    config.device_address = address;
    config.scl_speed_hz = 100000;
    return i2c_master_bus_add_device(bus, &config, &dev);
}
static esp_err_t read_reg(i2c_master_dev_handle_t dev, uint8_t reg, void *data, size_t size) {
    return dev ? i2c_master_transmit_receive(dev, &reg, 1, static_cast<uint8_t *>(data), size, 100)
               : ESP_ERR_NOT_FOUND;
}
static esp_err_t write_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t value) {
    uint8_t bytes[] = {reg, value};
    return dev ? i2c_master_transmit(dev, bytes, sizeof(bytes), 100) : ESP_ERR_NOT_FOUND;
}
static int bcd(uint8_t value) {
    return (value >> 4) * 10 + (value & 15);
}
static uint8_t encode(int value) {
    return (value / 10 << 4) | (value % 10);
}
void rtc_init() {
    add_device(bsp_i2c_get_handle(), 0x32, rtc);
}
bool rtc_load() {
    uint8_t data[7]{}, flags = 0;
    if (read_reg(rtc, 0x1D, &flags, 1) != ESP_OK || (flags & 2) || read_reg(rtc, 0x10, data, 7) != ESP_OK)
        return false;
    tm t{};
    t.tm_sec = bcd(data[0] & 0x7F);
    t.tm_min = bcd(data[1] & 0x7F);
    t.tm_hour = bcd(data[2] & 0x3F);
    t.tm_mday = bcd(data[4] & 0x3F);
    t.tm_mon = bcd(data[5] & 0x1F) - 1;
    t.tm_year = bcd(data[6]) + 100;
    if (t.tm_year < 124 || t.tm_year > 199 || t.tm_mon < 0 || t.tm_mon > 11 || t.tm_mday < 1 ||
        t.tm_mday > 31 || t.tm_hour > 23 || t.tm_min > 59 || t.tm_sec > 59)
        return false;
    time_t epoch = calendar_utc(t);
    if (epoch < 1704067200)
        return false;
    timeval tv{epoch, 0};
    return settimeofday(&tv, nullptr) == 0;
}
bool rtc_save(time_t epoch) {
    if (!rtc)
        return false;
    tm t{};
    gmtime_r(&epoch, &t);
    uint8_t control = 0, flags = 0;
    if (read_reg(rtc, 0x1E, &control, 1) != ESP_OK)
        return false;
    uint8_t bytes[] = {0x10,
                       encode(t.tm_sec),
                       encode(t.tm_min),
                       encode(t.tm_hour),
                       static_cast<uint8_t>(1 << t.tm_wday),
                       encode(t.tm_mday),
                       encode(t.tm_mon + 1),
                       encode(t.tm_year - 100)};
    if (write_reg(rtc, 0x1E, control | 0x40) != ESP_OK)
        return false;
    auto err = i2c_master_transmit(rtc, bytes, sizeof(bytes), 100);
    auto resume = write_reg(rtc, 0x1E, control & ~0x40);
    if (err != ESP_OK || resume != ESP_OK)
        return false;
    if (read_reg(rtc, 0x1D, &flags, 1) == ESP_OK)
        write_reg(rtc, 0x1D, flags & ~2);
    // M5Stack's RX8130 init enables the fitted supercapacitor backup circuit.
    uint8_t backup = 0;
    if (read_reg(rtc, 0x1F, &backup, 1) == ESP_OK)
        write_reg(rtc, 0x1F, backup | 0x30);
    return true;
}
bool storage_mount() {
    std::lock_guard<std::mutex> guard(files);
    if (mounted)
        return true;
    bsp_sdcard_cfg_t config{};
    auto err = bsp_sdcard_sdspi_mount(&config);
    mounted = err == ESP_OK;
    if (!mounted)
        bsp_sdcard_unmount();
    {
        Guard g;
        state().sd_mounted = mounted;
        snprintf(state().storage, sizeof(state().storage), "SD SPI mount: %s", esp_err_to_name(err));
    }
    return mounted;
}
bool storage_write(const char *name, const void *data, size_t size) {
    if (!storage_mount())
        return false;
    std::lock_guard<std::mutex> guard(files);
    char path[160];
    snprintf(path, sizeof(path), "/sdcard/%s", name);
    FILE *file = fopen(path, "wb");
    bool ok = false;
    if (file) {
        ok = fwrite(data, 1, size, file) == size;
        ok = fclose(file) == 0 && ok;
    }
    {
        Guard g;
        snprintf(state().last_file, sizeof(state().last_file), "%s: %s", ok ? "Saved" : "Write failed", name);
        if (!ok)
            snprintf(state().storage, sizeof(state().storage), "SD write failed; check card");
    }
    return ok;
}
static void log_row(const State &s) {
    std::lock_guard<std::mutex> guard(files);
    if (!mounted)
        return;
    FILE *file = fopen("/sdcard/dashboard.csv", "a");
    bool ok = false;
    if (file) {
        fseek(file, 0, SEEK_END);
        if (ftell(file) == 0)
            fputs("utc,clock_valid,imu_valid,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps,power_valid,bus_v,current_a,"
                  "power_w,wifi_connected,rssi_dbm\n",
                  file);
        ok = fprintf(file, "%lld,%d,%d,%.5f,%.5f,%.5f,%.3f,%.3f,%.3f,%d,%.5f,%.5f,%.5f,%d,%d\n",
                     s.clock_valid ? (long long)time(nullptr) : 0LL, s.clock_valid, s.imu_valid,
                     s.acceleration[0], s.acceleration[1], s.acceleration[2], s.gyro[0], s.gyro[1], s.gyro[2],
                     s.power_valid, s.bus_voltage, s.current, s.watts, s.connected, s.rssi) > 0;
        ok = fclose(file) == 0 && ok;
    }
    Guard g;
    if (ok)
        ++state().logged_rows;
    else {
        state().logging = false;
        snprintf(state().storage, sizeof(state().storage), "Logging stopped: SD write failed");
    }
}
static uint8_t crc(const uint8_t *bytes, int count) {
    uint8_t c = 0xFF;
    while (count--) {
        c ^= *bytes++;
        for (int i = 0; i < 8; ++i)
            c = c & 0x80 ? (c << 1) ^ 0x31 : c << 1;
    }
    return c;
}
static void scan_sensors() {
    if (!external_bus) {
        // Current official Tab5 pin map: Grove yellow/SDA G53, white/SCL G54.
        i2c_master_bus_config_t bus{};
        bus.i2c_port = I2C_NUM_0;
        bus.sda_io_num = GPIO_NUM_53;
        bus.scl_io_num = GPIO_NUM_54;
        bus.clk_source = I2C_CLK_SRC_DEFAULT;
        bus.glitch_ignore_cnt = 7;
        bus.flags.enable_internal_pullup = true;
        auto err = i2c_new_master_bus(&bus, &external_bus);
        if (err != ESP_OK) {
            Guard g;
            snprintf(state().external, sizeof(state().external), "External I2C: %s", esp_err_to_name(err));
            return;
        }
        auto exp = bsp_io_expander_init();
        if (exp) {
            esp_io_expander_set_dir(exp, IO_EXPANDER_PIN_NUM_2, IO_EXPANDER_OUTPUT);
            esp_io_expander_set_level(exp, IO_EXPANDER_PIN_NUM_2, 1);
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    std::string found = "Grove SDA 53 / SCL 54, 100 kHz\n";
    for (int address = 8; address < 120; ++address)
        if (i2c_master_probe(external_bus, address, 10) == ESP_OK) {
            char text[24];
            snprintf(text, sizeof(text), "0x%02X ", address);
            found += text;
        }
    if (!sht)
        add_device(external_bus, 0x44, sht);
    if (!sht)
        add_device(external_bus, 0x45, sht);
    if (!light)
        add_device(external_bus, 0x23, light);
    if (light) {
        uint8_t mode = 0x10;
        i2c_master_transmit(light, &mode, 1, 100);
    }
    found += "\nSupported: SHT30/31 at 44/45, BH1750 at 23";
    Guard g;
    snprintf(state().external, sizeof(state().external), "%s", found.c_str());
}
static void external_sample() {
    {
        Guard g;
        state().external_valid = false;
        state().light_valid = false;
    }
    if (sht) {
        uint8_t cmd[] = {0x24, 0x00}, data[6]{};
        if (i2c_master_transmit(sht, cmd, 2, 100) == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(20));
            if (i2c_master_receive(sht, data, 6, 100) == ESP_OK && crc(data, 2) == data[2] &&
                crc(data + 3, 2) == data[5]) {
                Guard g;
                state().external_valid = true;
                state().external_temperature = -45 + 175 * ((data[0] << 8) | data[1]) / 65535.f;
                state().external_humidity = 100 * ((data[3] << 8) | data[4]) / 65535.f;
            } else {
                Guard g;
                state().external_valid = false;
            }
        }
    }
    if (light) {
        uint8_t data[2]{};
        if (i2c_master_receive(light, data, 2, 100) == ESP_OK) {
            Guard g;
            state().lux = ((data[0] << 8) | data[1]) / 1.2f;
            state().light_valid = true;
        }
    }
}
void hardware_task(void *) {
    rtc_init();
    bool rtc_ok = rtc_load();
    ESP_LOGI("time", "RTC load: %s", rtc_ok ? "valid UTC" : "unavailable/invalid; waiting for NTP");
    bmi270_handle_t *imu = nullptr;
    bmi270_driver_config_t config{};
    config.addr = BMI270_I2C_ADDRESS_L;
    config.interface = BMI270_USE_I2C;
    config.i2c_bus = bsp_i2c_get_handle();
    auto err = bmi270_create(&config, &imu);
    if (err == ESP_OK) {
        bmi270_config_t c{BMI270_ACC_ODR_50_HZ, BMI270_ACC_RANGE_4_G, BMI270_GYR_ODR_50_HZ,
                          BMI270_GYR_RANGE_500_DPS};
        err = bmi270_start(imu, &c);
    }
    {
        Guard g;
        snprintf(state().imu_error, sizeof(state().imu_error), "BMI270: %s", esp_err_to_name(err));
    }
    ESP_LOGI("hardware", "BMI270 startup: %s", esp_err_to_name(err));
    if (err != ESP_OK)
        imu = nullptr;
    auto power = add_device(bsp_i2c_get_handle(), 0x41, ina);
    if (power == ESP_OK) {
        uint8_t c[] = {0x00, 0x05, 0x27};
        power = i2c_master_transmit(ina, c, sizeof(c), 100);
    }
    auto exp = bsp_io_expander1_init();
    const auto charger = charger_init(exp);
    ESP_LOGI("charger", "Official Tab5 charge/QC startup: %s", esp_err_to_name(charger));
    {
        Guard g;
        snprintf(state().power_error, sizeof(state().power_error), "INA226: %s; charger/QC: %s",
                 esp_err_to_name(power), esp_err_to_name(charger));
    }
    auto s = settings();
    uart_config_t uart{};
    uart.baud_rate = s.baud;
    uart.data_bits = UART_DATA_8_BITS;
    uart.parity = UART_PARITY_DISABLE;
    uart.stop_bits = UART_STOP_BITS_1;
    uart.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uart.source_clk = UART_SCLK_DEFAULT;
    auto serial = uart_driver_install(UART_NUM_1, 2048, 0, 0, nullptr, 0);
    if (serial == ESP_OK)
        serial = uart_param_config(UART_NUM_1, &uart);
    if (serial == ESP_OK)
        serial = uart_set_pin(UART_NUM_1, 20, 21, 34, UART_PIN_NO_CHANGE);
    if (serial == ESP_OK)
        serial = uart_set_mode(UART_NUM_1, UART_MODE_RS485_HALF_DUPLEX);
    {
        Guard g;
        snprintf(state().rs485, sizeof(state().rs485), "RS-485 %s; TX20 RX21 DIR34; 8N1",
                 esp_err_to_name(serial));
    }
    int64_t last_second = 0, last_log = 0;
    uint32_t touches = foundation::snapshot().touches, last_baud = s.baud;
    bool dimmed = false, rtc_synced = false;
    DisplayActivity display_activity;
    BatteryMonitor battery;
    std::string rx;
    while (true) {
        auto now = esp_timer_get_time();
        s = settings();
        Request request;
        while (receive(request, 0))
            switch (request.command) {
            case Command::ScanWifi:
            case Command::Reconnect:
                network_request(request.command);
                break;
            case Command::Refresh:
                content_refresh();
                break;
            case Command::RefreshNews:
                content_refresh_news();
                break;
            case Command::MountSD:
                storage_mount();
                break;
            case Command::ToggleLog: {
                bool ok = storage_mount();
                Guard g;
                if (ok)
                    state().logging = !state().logging;
                break;
            }
            case Command::ScanSensors:
                scan_sensors();
                break;
            case Command::SendRS485:
                if (serial == ESP_OK) {
                    int length = strlen(request.text);
                    int sent = uart_write_bytes(UART_NUM_1, request.text, length);
                    Guard g;
                    if (sent > 0)
                        state().tx_bytes += sent;
                }
                break;
            case Command::AudioStart:
            case Command::AudioStop:
            case Command::Record:
            case Command::Tone:
                audio_request(request.command);
                break;
            case Command::CameraStart:
            case Command::CameraStop:
            case Command::Capture:
                camera_request(request.command);
                break;
            }
        if (imu) {
            float a[3]{}, g[3]{};
            auto result = bmi270_get_acce_data(imu, a, a + 1, a + 2);
            if (result == ESP_OK)
                result = bmi270_get_gyro_data(imu, g, g + 1, g + 2);
            Guard guard;
            state().imu_valid = result == ESP_OK;
            if (result != ESP_OK)
                snprintf(state().imu_error, sizeof(state().imu_error), "BMI270 read: %s",
                         esp_err_to_name(result));
            if (result == ESP_OK) {
                std::copy(a, a + 3, state().acceleration);
                std::copy(g, g + 3, state().gyro);
                ++state().motion_samples;
                if (s.motion_wake && motion_detected(g, MOTION_WAKE_DPS[s.motion_sensitivity]))
                    state().last_motion_us = now;
            }
        }
        if (serial == ESP_OK) {
            if (s.baud != last_baud) {
                uart_set_baudrate(UART_NUM_1, s.baud);
                last_baud = s.baud;
            }
            uint8_t buffer[64];
            int count = uart_read_bytes(UART_NUM_1, buffer, sizeof(buffer), 0);
            if (count > 0) {
                for (int i = 0; i < count; ++i) {
                    char b[4];
                    snprintf(b, sizeof(b), "%02X ", buffer[i]);
                    rx += b;
                }
                if (rx.size() > 480)
                    rx.erase(0, rx.size() - 480);
                Guard g;
                state().rx_bytes += count;
                snprintf(state().rs485, sizeof(state().rs485), "%s", rx.c_str());
            }
        }
        if (now - last_second >= 1000000) {
            last_second = now;
            if (ina) {
                uint8_t bus[2]{}, shunt[2]{};
                bool ok = read_reg(ina, 2, bus, 2) == ESP_OK && read_reg(ina, 1, shunt, 2) == ESP_OK;
                Guard g;
                state().power_valid = ok;
                if (!ok)
                    snprintf(state().power_error, sizeof(state().power_error),
                             "INA226 read failed; no current sample");
                if (ok) {
                    state().bus_voltage = ((bus[0] << 8) | bus[1]) * 0.00125f;
                    // Tab5 shunt polarity: negative raw current is charging; normalize to +charge.
                    state().current = -static_cast<int16_t>((shunt[0] << 8) | shunt[1]) * 0.0000025f / 0.005f;
                    state().watts = state().bus_voltage * state().current;
                }
            }
            if (exp) {
                uint32_t level = 0;
                if (esp_io_expander_get_level(exp, IO_EXPANDER_PIN_NUM_6, &level) == ESP_OK) {
                    Guard g;
                    state().charge_led = level ? 1 : 0;
                }
            }
            external_sample();
            {
                Guard g;
                battery.sample(state().power_valid, state().bus_voltage, state().current);
                state().battery_level = battery.percent;
                state().charge_state = battery.charge;
                state().battery_low = battery.low;
            }
            time_t utc = time(nullptr);
            tm local{};
            localtime_r(&utc, &local);
            char clock[24], date[80];
            bool valid = utc >= 1704067200;
            strftime(clock, sizeof(clock), "%I:%M %p", &local);
            strftime(date, sizeof(date), "%A, %d %B %Y", &local);
            {
                Guard g;
                state().clock_valid = valid;
                snprintf(state().clock, sizeof(state().clock), "%s", valid ? clock : "--:--:--");
                snprintf(state().date, sizeof(state().date), "%s", valid ? date : "Waiting for RTC / NTP");
                state().health_seconds = now / 1000000;
                state().free_internal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
                state().min_internal = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
            }
            if (!rtc_synced && snapshot().ntp_synced) {
                rtc_synced = rtc_save(utc);
                ESP_LOGI("time", "RTC save: %s", rtc_synced ? "OK" : "failed");
            }
            auto h = foundation::snapshot();
            bool touched = h.touches != touches;
            touches = h.touches;
            auto activity = snapshot();
            bool lit = display_activity.on(now, s.sleep_seconds, s.sound_wake, touched, activity.last_sound_us,
                                           s.motion_wake ? s.motion_wake_seconds : 0, activity.last_motion_us);
            if (lit && dimmed) {
                if (bsp_display_brightness_set(h.brightness) == ESP_OK)
                    dimmed = false;
            } else if (!lit && !dimmed) {
                if (bsp_display_backlight_off() == ESP_OK)
                    dimmed = true;
            }
            if (activity.logging && now - last_log >= int64_t(s.log_seconds) * 1000000) {
                last_log = now;
                log_row(activity);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(s.sample_ms));
    }
}
} // namespace app
