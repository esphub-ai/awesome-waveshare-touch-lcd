# Native Waveshare ESP-IDF sources retain upstream copyright and license.
include(FetchContent)
if(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-4-3c")
    set(vendor_url "https://codeload.github.com/waveshareteam/ESP32-S3-Touch-LCD-4.3C/tar.gz/d3ad4603483d41fe08b2227ba57ebb3cb6b1e027")
    set(vendor_hash "07b25a3f7a31ff4a82c84c2d67c7de7bdedd6cd91cda70226560665d8f938447")
    set(vendor_path "examples/esp-idf/13_lvgl_codec")
    set(vendor_patch "esphub-c43.patch")
elseif(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-7c-box")
    set(vendor_url "https://codeload.github.com/waveshareteam/ESP32-S3-Touch-LCD-7C/tar.gz/32387f2bc52ecb53e5c5cff644b37607530c76a1")
    set(vendor_hash "674d07c571479ad44ef3cb3a3cc6f514ad9c37c45bd23b16fcc95c6224266cbb")
    set(vendor_path "example/esp-idf/10_LVGL_CODEC")
    set(vendor_patch "esphub-c7.patch")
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
