#include "app_model.hpp"
#include "bsp/m5stack_tab5.h"
#include "driver/ledc.h"
#include "esp_heap_caps.h"
#include "esp_video_device.h"
#include "esp_video_init.h"
#include "esp_video_ioctl.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "linux/videodev2.h"
#include "quirc.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <fcntl.h>
#include <mutex>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <vector>
namespace app {
static std::atomic<unsigned> requests{0};
static std::mutex frame_mutex;
static std::vector<uint16_t> frame;
static uint32_t frame_generation = 0;
void camera_request(Command c) {
    requests.fetch_or(c == Command::CameraStart ? 1 : c == Command::CameraStop ? 2 : 4);
}
bool camera_copy(uint16_t *pixels, size_t count, uint32_t &generation) {
    std::lock_guard<std::mutex> g(frame_mutex);
    if (frame_generation == generation || frame.size() != count)
        return false;
    memcpy(pixels, frame.data(), count * 2);
    generation = frame_generation;
    return true;
}
static esp_err_t camera_clock() {
    // M5Stack demo: camera XCLK GPIO36 at 24 MHz. Separate timer from backlight.
    ledc_timer_config_t timer{};
    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.duty_resolution = LEDC_TIMER_1_BIT;
    timer.timer_num = LEDC_TIMER_2;
    timer.freq_hz = 24000000;
    timer.clk_cfg = LEDC_USE_PLL_DIV_CLK;
    auto err = ledc_timer_config(&timer);
    if (err != ESP_OK)
        return err;
    ledc_channel_config_t channel{};
    channel.gpio_num = 36;
    channel.speed_mode = LEDC_LOW_SPEED_MODE;
    channel.channel = LEDC_CHANNEL_2;
    channel.timer_sel = LEDC_TIMER_2;
    channel.duty = 1;
    return ledc_channel_config(&channel);
}
void camera_task(void *) {
    bool initialized = false, active = false, capture = false;
    int fd = -1, width = 0, height = 0, type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    void *buffers[2]{};
    size_t lengths[2]{};
    bool swap = false;
    std::vector<uint16_t> preview(320 * 240);
    quirc *decoder = quirc_new();
    auto *qr_code = static_cast<quirc_code *>(
        heap_caps_calloc(1, sizeof(quirc_code), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    auto *qr_data = static_cast<quirc_data *>(
        heap_caps_calloc(1, sizeof(quirc_data), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (decoder && quirc_resize(decoder, 320, 240) != 0) {
        quirc_destroy(decoder);
        decoder = nullptr;
    }
    uint32_t frames = 0;
    while (true) {
        unsigned request = requests.exchange(0);
        if (request & 2) {
            if (active)
                ioctl(fd, VIDIOC_STREAMOFF, &type);
            active = false;
            Guard g;
            state().camera_active = false;
            state().camera_valid = false;
            snprintf(state().camera_status, sizeof(state().camera_status), "Camera stopped");
        }
        if (request & 4)
            capture = true;
        if (request & 1) {
            esp_err_t err = ESP_OK;
            if (!initialized) {
                err = camera_clock();
                if (err == ESP_OK)
                    err = bsp_camera_start(nullptr);
                if (err == ESP_OK) {
                    fd = open(BSP_CAMERA_DEVICE, O_RDWR);
                    if (fd < 0)
                        err = ESP_FAIL;
                    else {
                        timeval timeout{2, 0};
                        if (ioctl(fd, VIDIOC_S_DQBUF_TIMEOUT, &timeout) != 0)
                            err = ESP_FAIL;
                    }
                }
                if (err == ESP_OK) {
                    v4l2_format format{};
                    format.type = type;
                    if (ioctl(fd, VIDIOC_G_FMT, &format) != 0)
                        err = ESP_FAIL;
                    else {
                        format.fmt.pix.pixelformat = V4L2_PIX_FMT_RGB565;
                        if (ioctl(fd, VIDIOC_S_FMT, &format) != 0) {
                            format.fmt.pix.pixelformat = V4L2_PIX_FMT_RGB565X;
                            if (ioctl(fd, VIDIOC_S_FMT, &format) != 0)
                                err = ESP_ERR_NOT_SUPPORTED;
                            else
                                swap = true;
                        }
                        if (err == ESP_OK) {
                            width = format.fmt.pix.width;
                            height = format.fmt.pix.height;
                        }
                    }
                }
                if (err == ESP_OK) {
                    v4l2_requestbuffers req{};
                    req.count = 2;
                    req.type = type;
                    req.memory = V4L2_MEMORY_MMAP;
                    if (ioctl(fd, VIDIOC_REQBUFS, &req) != 0 || req.count < 2)
                        err = ESP_FAIL;
                    for (unsigned i = 0; i < 2 && err == ESP_OK; ++i) {
                        v4l2_buffer b{};
                        b.type = type;
                        b.memory = V4L2_MEMORY_MMAP;
                        b.index = i;
                        if (ioctl(fd, VIDIOC_QUERYBUF, &b) != 0) {
                            err = ESP_FAIL;
                            break;
                        }
                        buffers[i] =
                            mmap(nullptr, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, b.m.offset);
                        lengths[i] = b.length;
                        if (buffers[i] == MAP_FAILED || !buffers[i]) {
                            buffers[i] = nullptr;
                            err = ESP_ERR_NO_MEM;
                            break;
                        }
                    }
                }
                initialized = err == ESP_OK;
                if (!initialized) {
                    for (int i = 0; i < 2; ++i)
                        if (buffers[i]) {
                            munmap(buffers[i], lengths[i]);
                            buffers[i] = nullptr;
                        }
                    if (fd >= 0) {
                        close(fd);
                        fd = -1;
                    }
                    esp_video_deinit();
                }
            }
            if (initialized && !active) {
                for (unsigned i = 0; i < 2; ++i) {
                    v4l2_buffer b{};
                    b.type = type;
                    b.memory = V4L2_MEMORY_MMAP;
                    b.index = i;
                    if (ioctl(fd, VIDIOC_QBUF, &b) != 0)
                        err = ESP_FAIL;
                }
                if (err == ESP_OK && ioctl(fd, VIDIOC_STREAMON, &type) != 0)
                    err = ESP_FAIL;
                active = err == ESP_OK;
            }
            {
                Guard g;
                state().camera_active = active;
                snprintf(state().camera_status, sizeof(state().camera_status), "Camera %s (%dx%d)",
                         esp_err_to_name(err), width, height);
            }
        }
        if (!active) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        v4l2_buffer b{};
        b.type = type;
        b.memory = V4L2_MEMORY_MMAP;
        if (ioctl(fd, VIDIOC_DQBUF, &b) != 0 || b.index >= 2) {
            active = false;
            Guard g;
            state().camera_valid = false;
            state().camera_active = false;
            snprintf(state().camera_status, sizeof(state().camera_status), "Camera frame read failed");
            continue;
        }
        auto *pixels = static_cast<uint16_t *>(buffers[b.index]);
        if (width > 0 && height > 0 && lengths[b.index] >= size_t(width) * height * 2) {
            // Preview preserves sensor orientation; a centered 4:3 crop is scaled to 320x240.
            int crop_width = std::min(width, height * 4 / 3), crop_height = std::min(height, width * 3 / 4);
            for (int y = 0; y < 240; ++y)
                for (int x = 0; x < 320; ++x) {
                    int sx = (width - crop_width) / 2 + x * crop_width / 320,
                        sy = (height - crop_height) / 2 + y * crop_height / 240;
                    uint16_t value = pixels[sy * width + sx];
                    preview[y * 320 + x] = swap ? (value >> 8) | (value << 8) : value;
                }
            {
                std::lock_guard<std::mutex> g(frame_mutex);
                frame = preview;
                ++frame_generation;
            }
            {
                Guard g;
                state().camera_valid = true;
                state().camera_frames = ++frames;
            }
            if (decoder && qr_code && qr_data && frames % 10 == 0) {
                int w, h;
                uint8_t *image = quirc_begin(decoder, &w, &h);
                for (int i = 0; i < w * h; ++i) {
                    uint16_t p = preview[i];
                    image[i] = (((p >> 11) & 31) * 255 / 31 * 77 + ((p >> 5) & 63) * 255 / 63 * 150 +
                                (p & 31) * 255 / 31 * 29) >>
                               8;
                }
                quirc_end(decoder);
                for (int i = 0; i < quirc_count(decoder); ++i) {
                    quirc_extract(decoder, i, qr_code);
                    auto error = quirc_decode(qr_code, qr_data);
                    if (error == QUIRC_ERROR_DATA_ECC) {
                        quirc_flip(qr_code);
                        error = quirc_decode(qr_code, qr_data);
                    }
                    if (error == QUIRC_SUCCESS) {
                        Guard g;
                        snprintf(state().qr, sizeof(state().qr), "%.*s", std::min(qr_data->payload_len, 500),
                                 reinterpret_cast<const char *>(qr_data->payload));
                        break;
                    }
                }
            }
            if (capture) {
                std::vector<uint8_t> ppm;
                const char header[] = "P6\n320 240\n255\n";
                ppm.insert(ppm.end(), header, header + strlen(header));
                for (uint16_t p : preview) {
                    ppm.push_back(((p >> 11) & 31) * 255 / 31);
                    ppm.push_back(((p >> 5) & 63) * 255 / 63);
                    ppm.push_back((p & 31) * 255 / 31);
                }
                char name[64];
                snprintf(name, sizeof(name), "photo-%lld.ppm", static_cast<long long>(time(nullptr)));
                bool ok = storage_write(name, ppm.data(), ppm.size());
                {
                    Guard g;
                    snprintf(state().camera_status, sizeof(state().camera_status), "Snapshot %s: %s",
                             ok ? "saved" : "failed", name);
                }
                capture = false;
            }
        }
        if (ioctl(fd, VIDIOC_QBUF, &b) != 0) {
            active = false;
            Guard g;
            state().camera_active = false;
            snprintf(state().camera_status, sizeof(state().camera_status), "Camera buffer queue failed");
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
} // namespace app
