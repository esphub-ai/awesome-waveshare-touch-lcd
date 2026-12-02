# Per-board sdkconfig layering for multi-board Waveshare ESP32-S3 Touch LCD Xiaozhi builds.
set(_xiaozhi_defaults "sdkconfig.defaults")

if(NOT EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-7c-box")
    list(APPEND _xiaozhi_defaults "${EH_PROJECT_DIR}/configs/qio.defaults")
endif()

if(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-3-5" OR EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-3-5b")
    list(APPEND _xiaozhi_defaults
        "${EH_PROJECT_DIR}/configs/no_aec.defaults"
        "${EH_PROJECT_DIR}/configs/camera_wechat.defaults")
elseif(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-1-85" OR EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-1-46")
    list(APPEND _xiaozhi_defaults "${EH_PROJECT_DIR}/configs/no_aec.defaults")
elseif(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-4-3c" OR EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-4b")
    list(APPEND _xiaozhi_defaults "${EH_PROJECT_DIR}/configs/rgb.defaults")
elseif(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-7c-box")
    list(APPEND _xiaozhi_defaults
        "${EH_PROJECT_DIR}/configs/rgb.defaults"
        "${EH_PROJECT_DIR}/configs/es8389.defaults")
endif()

set(SDKCONFIG_DEFAULTS "${_xiaozhi_defaults}")
