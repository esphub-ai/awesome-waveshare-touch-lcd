include(FetchContent)

if(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-1-46")
    set(upstream_url "https://codeload.github.com/waveshareteam/ESP32-S3-Touch-LCD-1.46/tar.gz/119d787ed8361a0d4764fce58e34b74e658adc66")
    set(upstream_sha256 "ac0cac40c7ba3744e2e4009fa69520c8d3f85b46c193d835afec4b87d8b17503")
    set(upstream_path "examples/esp-idf/ESP32-S3-Touch-LCD-1.46-Test")
    set(upstream_patch "1-46/esphub.patch")
elseif(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-1-85")
    set(upstream_url "https://codeload.github.com/waveshareteam/ESP32-S3-Touch-LCD-1.85/tar.gz/de5f0ac66b850a23e52ec59fd404289e35be8efb")
    set(upstream_sha256 "ea262ba12c05f4f18dcbfbb1b26b50e95c955d37892f0c6fef99a045c9c2e092")
    set(upstream_path "examples/esp-idf/ESP32-S3-Touch-LCD-1.85-Test")
    set(upstream_patch "1-85/esphub.patch")
elseif(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-1-85c")
    set(upstream_url "https://codeload.github.com/waveshareteam/ESP32-S3-Touch-LCD-1.85C/tar.gz/27314d3f9f169bc42864fd93433636ec404ab097")
    set(upstream_sha256 "fdef5e19c980a076920a767f2e4a850c08bfa5819b0a55a00fac8afc0d0e7498")
    set(upstream_path "ESP-IDF/ESP32-S3-Touch-LCD-1.85C-Test")
    set(upstream_patch "1-85c/esphub.patch")
else()
    message(FATAL_ERROR "Unsupported Waveshare factory-test board: ${EH_BOARD_ID}")
endif()

FetchContent_Declare(waveshare_test_src
    URL "${upstream_url}"
    URL_HASH "SHA256=${upstream_sha256}"
    PATCH_COMMAND git apply --no-index --whitespace=nowarn "${EH_PROJECT_DIR}/patches/${upstream_patch}"
    SOURCE_SUBDIR esphub-fetch-only)
FetchContent_MakeAvailable(waveshare_test_src)

set(waveshare_test_dir "${waveshare_test_src_SOURCE_DIR}/${upstream_path}")
set(waveshare_test_component "${CMAKE_BINARY_DIR}/waveshare_test")
# IDF derives the component name from the directory, so the vendor main
# component needs its own name alongside EspHub's main component.
if(NOT EXISTS "${waveshare_test_component}/CMakeLists.txt")
    file(CREATE_LINK "${waveshare_test_dir}/main" "${waveshare_test_component}" SYMBOLIC)
endif()
list(APPEND EXTRA_COMPONENT_DIRS "${waveshare_test_dir}/components" "${waveshare_test_component}")

file(STRINGS "${waveshare_test_dir}/sdkconfig.defaults" waveshare_defaults)
list(FILTER waveshare_defaults EXCLUDE REGEX "^CONFIG_(PARTITION_TABLE_|SPIRAM_USE_CAPS_ALLOC)")
list(JOIN waveshare_defaults "\n" waveshare_defaults)
set(waveshare_defaults_path "${CMAKE_BINARY_DIR}/waveshare.sdkconfig.defaults")
file(CONFIGURE OUTPUT "${waveshare_defaults_path}" CONTENT "${waveshare_defaults}\n" @ONLY)
set(SDKCONFIG_DEFAULTS "${waveshare_defaults_path};${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.defaults")
