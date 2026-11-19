#include "app_model.hpp"
#include "bsp/m5stack_tab5.h"
#include "esp_codec_dev.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <vector>
namespace app {
static std::atomic<unsigned> requests{0};
void audio_request(Command c) {
    requests.fetch_or(c == Command::AudioStart  ? 1
                      : c == Command::AudioStop ? 2
                      : c == Command::Record    ? 4
                                                : 8);
}
static std::vector<uint8_t> wav_file(const std::vector<int16_t> &samples) {
    std::vector<uint8_t> out(44 + samples.size() * 2);
    auto put = [&](int offset, uint32_t value, int size) {
        for (int i = 0; i < size; ++i)
            out[offset + i] = value >> (8 * i);
    };
    memcpy(out.data(), "RIFF", 4);
    put(4, out.size() - 8, 4);
    memcpy(out.data() + 8, "WAVEfmt ", 8);
    put(16, 16, 4);
    put(20, 1, 2);
    put(22, 1, 2);
    put(24, 16000, 4);
    put(28, 32000, 4);
    put(32, 2, 2);
    put(34, 16, 2);
    memcpy(out.data() + 36, "data", 4);
    put(40, samples.size() * 2, 4);
    memcpy(out.data() + 44, samples.data(), samples.size() * 2);
    return out;
}
void audio_task(void *) {
    esp_codec_dev_handle_t mic = nullptr, speaker = nullptr;
    bool active = false, recording = false, manual = false;
    int64_t next_open = 0;
    std::vector<int16_t> record;
    esp_codec_dev_sample_info_t format{};
    format.sample_rate = 16000;
    format.channel = 2;
    format.bits_per_sample = 16;
    while (true) {
        unsigned request = requests.exchange(0);
        const auto config = settings();
        bool listen = config.sound_wake && config.sleep_seconds != 0;
        if (request & 2) {
            manual = false;
            if (active)
                esp_codec_dev_close(mic);
            active = false;
            recording = false;
            record.clear();
            Guard g;
            state().audio_active = false;
            state().recording = false;
            state().audio_valid = false;
            snprintf(state().audio_status, sizeof(state().audio_status), "Microphone stopped");
        }
        if (request & 8) {
            if (active) {
                esp_codec_dev_close(mic);
                active = false;
            }
            if (!speaker)
                speaker = bsp_audio_codec_speaker_init();
            auto err = speaker ? esp_codec_dev_open(speaker, &format) : ESP_FAIL;
            if (err == ESP_OK) {
                esp_codec_dev_set_out_vol(speaker, 25);
                int16_t tone[512];
                for (int block = 0; block < 12; ++block) {
                    for (int i = 0; i < 256; ++i)
                        tone[i * 2] = tone[i * 2 + 1] = static_cast<int16_t>(
                            3000 * sin(2 * 3.141592653589793 * 440 * (block * 256 + i) / 16000));
                    err = esp_codec_dev_write(speaker, tone, sizeof(tone));
                    if (err != ESP_OK)
                        break;
                }
                esp_codec_dev_close(speaker);
            }
            {
                Guard g;
                snprintf(state().audio_status, sizeof(state().audio_status), "Speaker test: %s",
                         esp_err_to_name(err));
                state().audio_active = false;
                state().audio_valid = false;
            }
            recording = false;
            record.clear();
        }
        if (request & (1 | 4))
            manual = true;
        if (active && !manual && !listen && !recording) {
            esp_codec_dev_close(mic);
            active = false;
            Guard g;
            state().audio_active = state().audio_valid = false;
        }
        if ((request & (1 | 4)) || (listen && !active && esp_timer_get_time() >= next_open)) {
            next_open = esp_timer_get_time() + 5000000;
            if (!mic)
                mic = bsp_audio_codec_microphone_init();
            auto err = mic ? ESP_OK : ESP_FAIL;
            if (!active && mic) {
                err = esp_codec_dev_open(mic, &format);
                if (err == ESP_OK) {
                    esp_codec_dev_set_in_gain(mic, 24);
                    active = true;
                }
            }
            if ((request & 4) && active) {
                record.clear();
                record.reserve(16000 * 5);
                recording = true;
            }
            Guard g;
            state().audio_active = active;
            state().recording = recording;
            snprintf(state().audio_status, sizeof(state().audio_status), "Microphone: %s%s",
                     esp_err_to_name(err), recording ? " / recording 5 seconds" : "");
        }
        if (!active) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        int16_t raw[512];
        auto err = esp_codec_dev_read(mic, raw, sizeof(raw));
        if (err != ESP_OK) {
            esp_codec_dev_close(mic);
            active = false;
            recording = false;
            Guard g;
            state().audio_active = false;
            state().audio_valid = false;
            state().recording = false;
            snprintf(state().audio_status, sizeof(state().audio_status), "Audio read: %s",
                     esp_err_to_name(err));
            continue;
        }
        double sum = 0, mean = 0;
        int peak = 0;
        int16_t wave[64];
        for (int i = 0; i < 256; ++i) {
            int sample = raw[i * 2];
            sum += sample * double(sample);
            mean += sample;
            peak = std::max(peak, std::abs(sample));
            if (i % 4 == 0)
                wave[i / 4] = sample;
            if (recording && record.size() < 16000 * 5)
                record.push_back(sample);
        }
        {
            Guard g;
            state().audio_valid = true;
            const double rms = sqrt(std::max(0.0, sum / 256 - (mean / 256) * (mean / 256))) / 32768.;
            state().audio_rms = rms;
            // Relative sound detection, not speech recognition or calibrated SPL.
            if (listen && (rms >= 0.010 || peak / 32768.f >= 0.10f))
                state().last_sound_us = esp_timer_get_time();
            state().audio_peak = peak / 32768.f;
            std::copy(wave, wave + 64, state().waveform);
        }
        if (recording && record.size() >= 16000 * 5) {
            auto wav = wav_file(record);
            char name[64];
            snprintf(name, sizeof(name), "audio-%lld.wav", static_cast<long long>(time(nullptr)));
            bool ok = storage_write(name, wav.data(), wav.size());
            recording = false;
            record.clear();
            Guard g;
            state().recording = false;
            snprintf(state().audio_status, sizeof(state().audio_status), "Recording %s: %.60s",
                     ok ? "saved" : "failed", name);
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}
} // namespace app
