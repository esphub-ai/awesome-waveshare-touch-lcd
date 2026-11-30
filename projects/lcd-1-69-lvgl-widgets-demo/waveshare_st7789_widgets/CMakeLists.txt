# Native Waveshare ST7789/CST816S example with the original LVGL 8 widgets UI.
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    FetchContent_Populate(waveshare_st7789_widgets_upstream
        URL "https://codeload.github.com/waveshareteam/ESP32-S3-Touch-LCD-1.69/tar.gz/f24f10d53d4cff5c2e2ac47a2e23da39a82454a6"
        URL_HASH "SHA256=359b13b02acd3581224de9e3d3928e127498e3d12f0061bcc127bd18131c5a54"
        PATCH_COMMAND git apply --no-index --whitespace=nowarn "${CMAKE_CURRENT_LIST_DIR}/esphub.patch")

    set(example "${waveshare_st7789_widgets_upstream_SOURCE_DIR}/examples/esp-idf/02_ESP_IDF_ST7789_LVGL")
    set(entry "${example}/main/main.c")
    set_source_files_properties("${entry}" PROPERTIES COMPILE_DEFINITIONS "app_main=waveshare_demo_main")
endif()

idf_component_register(
    SRCS ${entry}
    PRIV_REQUIRES driver esp_driver_gpio esp_driver_i2c esp_driver_spi esp_lcd)
