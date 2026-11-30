# Native Waveshare ESP-IDF camera preview and ST7789 board initialization.
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    FetchContent_Populate(waveshare_lcd2_camera_upstream
        URL "https://codeload.github.com/waveshareteam/ESP32-S3-Touch-LCD-2/tar.gz/20fe5d7ca263321e005d36e4bec72b9c793df6f4"
        URL_HASH "SHA256=b94935fbe16621317b478281504ab239ef0f0f6bac6930bd0b8852e14c83b722"
        PATCH_COMMAND git apply --no-index --whitespace=nowarn "${CMAKE_CURRENT_LIST_DIR}/esphub.patch")

    set(entry "${waveshare_lcd2_camera_upstream_SOURCE_DIR}/examples/esp-idf/05_lvgl_camera/main/main.c")
    set_source_files_properties("${entry}" PROPERTIES COMPILE_DEFINITIONS "app_main=waveshare_demo_main")
endif()

idf_component_register(
    SRCS ${entry}
    PRIV_REQUIRES driver esp_driver_gpio esp_driver_i2c esp_driver_ledc esp_driver_spi esp_lcd esp_timer)
