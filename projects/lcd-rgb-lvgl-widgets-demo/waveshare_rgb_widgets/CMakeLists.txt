# Waveshare's pinout and LCD initialization vary by model. All four
# upstream examples use the same official LVGL v9 widgets demo.
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set(patch_command "")
    if(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-4-3")
        set(board "4.3")
        set(commit "a15f116bd50d2ddd22d30c256780596679fcf788")
        set(sha256 "9defcc7c01ee67eb882557c14c9f59a9a11f66bd413514c49bd277b1a037355a")
    elseif(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-4-3b")
        set(board "4.3B")
        set(commit "9e1e8e301af49825c53a3e31cdd446d66467d1eb")
        set(sha256 "bbbe984867ac02f24750ddb6da1ddb1a2597413c4a3dcbef2fd7804ee57d3a4f")
    elseif(EH_BOARD_ID MATCHES "^waveshare/esp32-s3-touch-lcd-5b?$")
        set(board "5")
        set(commit "77252e5ebd2f1ff9b06e22d8693903c960652669")
        set(sha256 "d9d78963c42dc92be73795c001d44b33956b7a829159296abb6d828292be4965")
        set(patch_command PATCH_COMMAND git apply --no-index --whitespace=nowarn
            "${CMAKE_CURRENT_LIST_DIR}/lcd-5/esphub.patch")
    elseif(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-7")
        set(board "7")
        set(commit "f942d68a8c08f0d6ab322523b63d0ba0c1f3c7a6")
        set(sha256 "31a3040b37073d9fb1c2645eccd5e2171168bd75bc9d265f56e8ed9b57acec0f")
    else()
        message(FATAL_ERROR "No Waveshare RGB widgets port for ${EH_BOARD_ID}")
    endif()

    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    FetchContent_Populate(waveshare_rgb_widgets_upstream
        URL "https://codeload.github.com/waveshareteam/ESP32-S3-Touch-LCD-${board}/tar.gz/${commit}"
        URL_HASH "SHA256=${sha256}"
        ${patch_command})

    set(example "${waveshare_rgb_widgets_upstream_SOURCE_DIR}/examples/ESP-IDF/09_lvgl_v9_demo")
    set(sources "${example}/main/main.c" "${example}/components/waveshare_rgb_lcd_port.c")
    set(includes "${example}/components")
    set_source_files_properties("${example}/main/main.c"
        PROPERTIES COMPILE_DEFINITIONS "app_main=waveshare_demo_main")
endif()

idf_component_register(
    SRCS ${sources}
    PRIV_INCLUDE_DIRS ${includes}
    PRIV_REQUIRES driver esp_lcd esp_driver_gpio esp_driver_i2c)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    if(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-5b")
        # The 5B variant has the 1024 x 600 panel supported by the LCD-5 example.
        target_compile_definitions(${COMPONENT_LIB} PRIVATE EXAMPLE_USE_1024_600_LCD=1)
    elseif(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-7")
        # Use the example's GT911 touch path on the Waveshare touch board.
        target_compile_definitions(${COMPONENT_LIB} PRIVATE CONFIG_EXAMPLE_LCD_TOUCH_CONTROLLER_GT911=1)
    endif()

    idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
    target_compile_options(${lvgl_lib} PRIVATE -Wno-format)
endif()
