#include "bsp/m5stack_tab5.h"
#include "deck_ui.hpp"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "pc_link.hpp"

namespace {
constexpr const char *TAG = "deck";

// The deck lives on a USB cable, so make sure the battery charges from it.
// Same sequence as the manufacturer's HAL (M5Tab5-UserDemo): IOE2 P7 = CHG_EN,
// P5 = nCHG_QC_EN (active low). Select QC first, wait 50 ms, then enable charging.
esp_err_t charger_init() {
    esp_io_expander_handle_t exp = bsp_io_expander1_init();
    if (!exp)
        return ESP_ERR_NOT_FOUND;
    constexpr uint32_t enable = IO_EXPANDER_PIN_NUM_7;
    constexpr uint32_t qc = IO_EXPANDER_PIN_NUM_5;
    constexpr uint32_t controls = enable | qc;
    ESP_RETURN_ON_ERROR(esp_io_expander_set_level(exp, controls, 0), TAG, "preload charger controls");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_dir(exp, controls, IO_EXPANDER_OUTPUT), TAG, "charger direction");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_output_mode(exp, controls, IO_EXPANDER_OUTPUT_MODE_PUSH_PULL), TAG,
                        "charger drive");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_pullupdown(exp, controls, IO_EXPANDER_PULL_NONE), TAG, "charger pulls");
    vTaskDelay(pdMS_TO_TICKS(50));
    return esp_io_expander_set_level(exp, enable, 1);
}
} // namespace

extern "C" void app_main() {
    ESP_LOGI(TAG, "NoSweat PC Deck 1.0.0; IDF %s", esp_get_idf_version());
    esp_err_t nvs = nvs_flash_init();
    if (nvs == ESP_ERR_NVS_NO_FREE_PAGES || nvs == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs);

    bsp_display_cfg_t display_config{};
    display_config.lvgl_port_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    display_config.lvgl_port_cfg.task_stack = 16384;
    display_config.lvgl_port_cfg.task_affinity = 1;
    display_config.buffer_size = BSP_LCD_H_RES * CONFIG_BSP_LCD_DRAW_BUF_HEIGHT;
    display_config.double_buffer = true;
    display_config.flags.buff_dma = true;
    display_config.flags.sw_rotate = true;
    lv_display_t *display = bsp_display_start_with_config(&display_config);
    if (!display || !bsp_display_get_input_dev()) {
        ESP_LOGE(TAG, "Display/touch startup failed; see BSP log above");
        return;
    }
    ESP_LOGI(TAG, "Charger setup: %s", esp_err_to_name(charger_init()));

    pclink::start();

    if (!bsp_display_lock(5000)) {
        ESP_LOGE(TAG, "LVGL lock timed out");
        return;
    }
    bsp_display_rotate(display, LV_DISPLAY_ROTATION_90);
    // Leave CPU time for other tasks after each frame (software rotation is costly).
    lv_display_add_event_cb(
        display, [](lv_event_t *) { vTaskDelay(pdMS_TO_TICKS(10)); }, LV_EVENT_REFR_READY, nullptr);
    deck_ui_create();
    bsp_display_unlock();
    ESP_LOGI(TAG, "UI ready (1280x720). Start the PC agent to connect.");
    // Keep the shared USB port quiet so the PC agent sees mostly protocol lines.
    esp_log_level_set("*", ESP_LOG_WARN);
}
