idf_component_register(SRCS "main.cpp" "pc_link.cpp" "deck_ui.cpp" "weather_icon.cpp" "clock_font.c"
    INCLUDE_DIRS "."
    REQUIRES m5stack_tab5 nvs_flash esp_timer esp_system esp_driver_usb_serial_jtag json)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)
