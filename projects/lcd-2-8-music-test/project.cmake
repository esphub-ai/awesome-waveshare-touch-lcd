# Waveshare ESP-IDF demo sources retain their upstream copyright.
include(FetchContent)
if(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-2-8")
    set(vendor_demo "ESP32-S3-Touch-LCD-2.8-Test")
    set(vendor_url "https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-2.8/ESP32-S3-Touch-LCD-2.8-Demo.zip")
    set(vendor_hash "db9fb7ebb8ef773cc1218658c6a2e3d8adc5bb3883e360256a3acb16d073a773")
    set(vendor_patch "esphub-2-8.patch")
else()
    message(FATAL_ERROR "Board is unsupported by this Waveshare test: ${EH_BOARD_ID}")
endif()

FetchContent_Declare(waveshare_vendor
    URL "${vendor_url}"
    URL_HASH "SHA256=${vendor_hash}"
    PATCH_COMMAND git apply --no-index --whitespace=nowarn "${CMAKE_CURRENT_LIST_DIR}/${vendor_patch}")
FetchContent_GetProperties(waveshare_vendor)
if(NOT waveshare_vendor_POPULATED)
    FetchContent_Populate(waveshare_vendor)
endif()

set(vendor_dir "${waveshare_vendor_SOURCE_DIR}/ESP-IDF/${vendor_demo}")
# Give the vendor main component a distinct name so it can coexist with EspHub main.
set(vendor_component "${CMAKE_BINARY_DIR}/vendor_test")
if(NOT EXISTS "${vendor_component}/CMakeLists.txt")
    file(CREATE_LINK "${vendor_dir}/main" "${vendor_component}" SYMBOLIC)
endif()
list(APPEND EXTRA_COMPONENT_DIRS "${vendor_dir}/components" "${vendor_component}")
