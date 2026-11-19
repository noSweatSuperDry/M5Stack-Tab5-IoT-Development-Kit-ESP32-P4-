set(SERVICE_SOURCES services/settings.cpp services/network.cpp services/content.cpp
    services/hardware.cpp services/audio.cpp services/camera.cpp services/diagnostics.cpp)
idf_component_register(SRCS "main.cpp" "dashboard_ui.cpp" "foundation.cpp" "app_model.cpp" "settings_validation.cpp" "content_parser.cpp" "battery.cpp" "clock_font.c" ${SERVICE_SOURCES}
    INCLUDE_DIRS "."
    REQUIRES m5stack_tab5 nvs_flash esp_timer esp_system esp_psram
    esp_wifi esp_netif esp_event esp_http_client esp-tls json esp_driver_uart tinyxml2 quirc spiffs)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)
