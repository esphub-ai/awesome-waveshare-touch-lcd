include(FetchContent)

# Pinned Waveshare ESP-Brookesia Phone projects with the vendor SPIFFS music.
if(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-1-83")
    set(repo "ESP32-S3-Touch-LCD-1.83")
    set(commit "011c734bdab6c77f27e7b1c7bb1c37408f3f4478")
    set(hash "3325368b2ea866ff72d1efbf198c8db77dd403fcee1f674220e763f0dbfeb18a")
    set(variant "183")
elseif(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-4b")
    set(repo "ESP32-S3-Touch-LCD-4B")
    set(commit "673532b0da8484ddf6b9623415d95dec46c6ff4b")
    set(hash "544a571e3fad190122f0d1b5b7c4a57cee3b59878b8fbf657328a1a244b15e94")
    set(variant "4b")
else()
    message(FATAL_ERROR "Unsupported Waveshare phone board: ${EH_BOARD_ID}")
endif()

FetchContent_Declare(waveshare_phone
    URL "https://codeload.github.com/waveshareteam/${repo}/tar.gz/${commit}"
    URL_HASH "SHA256=${hash}"
    PATCH_COMMAND git apply --no-index --whitespace=nowarn "${EH_PROJECT_DIR}/patches/${variant}/esphub.patch")
FetchContent_GetProperties(waveshare_phone)
if(NOT waveshare_phone_POPULATED)
    FetchContent_Populate(waveshare_phone)
endif()
set(WAVESHARE_PHONE_SOURCE "${waveshare_phone_SOURCE_DIR}/examples/esp-idf/03_esp-brookesia")
list(APPEND EXTRA_COMPONENT_DIRS "${WAVESHARE_PHONE_SOURCE}/components" "${EH_PROJECT_DIR}/upstream_app")
if(variant STREQUAL "183")
    set(SDKCONFIG_DEFAULTS "sdkconfig.defaults;${EH_PROJECT_DIR}/sdkconfig.defaults.183")
endif()
