#include "app_model.hpp"
#include "bsp/m5stack_tab5.h"
#include "dashboard_ui.hpp"
#include "esp_chip_info.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "foundation.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

extern "C" void app_main() {
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    ESP_LOGI("dashboard", "NoSweatSuperDry 1.0.0; IDF %s; chip rev %u; PSRAM %u bytes", esp_get_idf_version(),
             chip.revision, static_cast<unsigned>(esp_psram_get_size()));
    ESP_ERROR_CHECK(foundation::init());
    app::init();
    app::load_settings();
    // The official BSP probes the touch controller to select the matching panel.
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
        ESP_LOGE("dashboard", "Display/touch startup failed. Check panel revision in preceding BSP logs.");
        return;
    }
    if (!bsp_display_lock(5000)) {
        ESP_LOGE("dashboard", "LVGL initialization lock timed out");
        return;
    }
    bsp_display_rotate(display, LV_DISPLAY_ROTATION_90);
    // Keep continuous software scrolling from monopolizing a CPU. The UI runs
    // on core 1 and leaves a bounded service/idle window after each refresh.
    // This callback runs in the LVGL task, never in the panel interrupt.
    lv_display_add_event_cb(
        display, [](lv_event_t *) { vTaskDelay(pdMS_TO_TICKS(20)); }, LV_EVENT_REFR_READY, nullptr);
    dashboard_ui_create();
    bsp_display_unlock();
    foundation::start();
    app::start_services();
    ESP_LOGI("dashboard", "UI ready: 1280x720 landscape. Physical touch validation required.");
}
