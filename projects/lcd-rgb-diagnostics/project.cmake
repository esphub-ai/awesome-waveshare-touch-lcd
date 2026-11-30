# Waveshare ESP-IDF demo sources retain their upstream copyright.
include(FetchContent)
if(EH_BOARD_ID MATCHES "^waveshare/esp32-s3-touch-lcd-2-1b?$")
    set(vendor_demo "ESP32-S3-Touch-LCD-2.1-Test")
    set(vendor_url "https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-2.1/ESP32-S3-Touch-LCD-2.1-Demo.zip")
    set(vendor_hash "ddb55c65b37cc204f071b505abc7636504a657485ae9f3fabcf8bcd9418654aa")
    set(vendor_patch "esphub-2-1.patch")
elseif(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-2-8b")
    set(vendor_demo "ESP32-S3-Touch-LCD-2.8B-Test")
    set(vendor_url "https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-2.8B/ESP32-S3-Touch-LCD-2.8B-Demo.zip")
    set(vendor_hash "5e706cca3d3eb651025547956e9101dd30b195c480793d7f5817413e13a9659c")
    set(vendor_patch "esphub-2-8b.patch")
elseif(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-2-8c")
    set(vendor_demo "ESP32-S3-Touch-LCD-2.8C-Test")
    set(vendor_url "https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-2.8C/ESP32-S3-Touch-LCD-2.8C-Demo.zip")
    set(vendor_hash "f93eff03664f7dded6f91f9c362fda0d7c870991b4fa99ccbcfdd3e57ce39cf5")
    set(vendor_patch "esphub-2-8c.patch")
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
