# Reuse Waveshare's original component definitions and board Kconfig. The
# firmware entrypoint is registered separately from EspHub's default main.
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Populate(waveshare_dualeye_upstream
    URL "https://codeload.github.com/waveshareteam/ESP32-S3-DualEye-Touch-LCD-1.28/tar.gz/c0eebfcbf7abebdaecfbed360a7e7c696df49440"
    URL_HASH "SHA256=9c3490f739e09c7eca66877568d6d1ed691ab1e251a7b04061b7ca75649bf187"
    PATCH_COMMAND git apply --no-index --whitespace=nowarn "${CMAKE_CURRENT_LIST_DIR}/esphub.patch")

set(example "${waveshare_dualeye_upstream_SOURCE_DIR}/examples/esp-idf/LCD_06_Music_Player")
set(vendor_component "${CMAKE_BINARY_DIR}/waveshare_dualeye")
file(COPY "${example}/main/" DESTINATION "${vendor_component}")
list(APPEND EXTRA_COMPONENT_DIRS "${example}/components" "${vendor_component}")
