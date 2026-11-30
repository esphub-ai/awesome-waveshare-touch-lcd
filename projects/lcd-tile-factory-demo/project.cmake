include(FetchContent)

# Waveshare factory applications. Upstream source and copyright stay in the archives.
if(EH_BOARD_ID STREQUAL "waveshare/esp32-c6-touch-lcd-1-47")
    set(repo "ESP32-C6-Touch-LCD-1.47")
    set(commit "643e6d1a0673190658bfc149c97ff8218daf2973")
    set(hash "e7819e2954d0202d5f15db4fdc99593e47529fe5f34ba95070508f6f3c95806c")
    set(source_path "examples/factory")
    set(variant "c6_147")
elseif(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-1-47")
    set(repo "ESP32-S3-Touch-LCD-1.47")
    set(commit "eaaeaa3aa79828d1a4259a776760083065459817")
    set(hash "64094474ef95c81a13d5775e3f0fd8a074a475b43d8c5a4c30388be7b8f92161")
    set(source_path "examples/factory")
    set(variant "s3_147")
elseif(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-1-54")
    set(repo "ESP32-S3-Touch-LCD-1.54")
    set(commit "cf676aa6351b7580c79f6d50a1a296a68e149273")
    set(hash "bbde1b6f2d32d746eb7d05c2989557fb3c9a1fb26024dae7ca418ff00354c711")
    set(source_path "examples/ESP32-S3-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory")
    set(variant "s3_154")
else()
    message(FATAL_ERROR "Unsupported Waveshare factory board: ${EH_BOARD_ID}")
endif()

FetchContent_Declare(waveshare_factory
    URL "https://codeload.github.com/waveshareteam/${repo}/tar.gz/${commit}"
    URL_HASH "SHA256=${hash}"
    PATCH_COMMAND git apply --no-index --whitespace=nowarn "${EH_PROJECT_DIR}/patches/${variant}/esphub.patch")
FetchContent_GetProperties(waveshare_factory)
if(NOT waveshare_factory_POPULATED)
    FetchContent_Populate(waveshare_factory)
endif()
set(WAVESHARE_FACTORY_SOURCE "${waveshare_factory_SOURCE_DIR}/${source_path}")
list(APPEND EXTRA_COMPONENT_DIRS
    "${WAVESHARE_FACTORY_SOURCE}/components"
    "${EH_PROJECT_DIR}/upstream_app")

if(NOT variant STREQUAL "c6_147")
    set(SDKCONFIG_DEFAULTS "sdkconfig.defaults;${EH_PROJECT_DIR}/sdkconfig.defaults.esp32s3")
endif()
if(variant STREQUAL "s3_154")
    list(APPEND SDKCONFIG_DEFAULTS "${EH_PROJECT_DIR}/sdkconfig.defaults.s3_154")
endif()
