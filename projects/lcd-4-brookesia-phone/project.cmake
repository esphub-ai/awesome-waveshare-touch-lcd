include(FetchContent)

# Waveshare's Touch LCD 4 demo uses the 480x480 phone UI with CAN and RS485.
FetchContent_Declare(waveshare_phone
    URL "https://codeload.github.com/waveshareteam/ESP32-S3-Touch-LCD-4/tar.gz/390aaba10e80f1ef08506cb8d7db5e41cea09273"
    URL_HASH "SHA256=805c20dce5d5f450a0f87bbe808ac2faa15d2e2b8eb2c6761ecab607082d188f"
    PATCH_COMMAND git apply --no-index --whitespace=nowarn "${EH_PROJECT_DIR}/esphub.patch")
FetchContent_GetProperties(waveshare_phone)
if(NOT waveshare_phone_POPULATED)
    FetchContent_Populate(waveshare_phone)
endif()
set(WAVESHARE_PHONE_SOURCE "${waveshare_phone_SOURCE_DIR}/examples/esp-idf/08_ESP32-S3-Touch-LCD-4-esp-brookesia")
list(APPEND EXTRA_COMPONENT_DIRS "${WAVESHARE_PHONE_SOURCE}/components" "${EH_PROJECT_DIR}/upstream_app")
