# Native Waveshare ESP-IDF sources retain upstream copyright and license.
include(FetchContent)
if(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-7b")
    set(vendor_url "https://codeload.github.com/waveshareteam/ESP32-S3-Touch-LCD-7B/tar.gz/c652c902db607f7ffb376257393cfd7657aa6428")
    set(vendor_hash "030300b7ed285fc42aa8bad20e61c7fa8aff00abd825b41cd56fb97dc0a0efc1")
    set(vendor_path "examples/ESP-IDF/16_LVGL_UI")
    set(vendor_patch "esphub-b7.patch")
else()
    message(FATAL_ERROR "Unsupported board: ${EH_BOARD_ID}")
endif()

FetchContent_Declare(waveshare_native
    URL "${vendor_url}"
    URL_HASH "SHA256=${vendor_hash}"
    PATCH_COMMAND git apply --no-index --whitespace=nowarn "${CMAKE_CURRENT_LIST_DIR}/${vendor_patch}")
FetchContent_GetProperties(waveshare_native)
if(NOT waveshare_native_POPULATED)
    FetchContent_Populate(waveshare_native)
endif()

set(vendor_dir "${waveshare_native_SOURCE_DIR}/${vendor_path}")
# Keep the renamed component beside components/ for its relative dependency overrides.
if(NOT EXISTS "${vendor_dir}/waveshare_demo")
    file(RENAME "${vendor_dir}/main" "${vendor_dir}/waveshare_demo")
endif()
list(APPEND EXTRA_COMPONENT_DIRS "${vendor_dir}/components" "${vendor_dir}/waveshare_demo")
