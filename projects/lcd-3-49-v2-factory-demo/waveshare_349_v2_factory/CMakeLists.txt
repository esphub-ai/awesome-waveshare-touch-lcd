if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set(ws_src "${CMAKE_CURRENT_BINARY_DIR}/ws349v2")
    set(ws_commit "1c157e6e8e68b89fd4dc400f46bf1724cb64a57e")

    if(NOT EXISTS "${ws_src}/ESP-IDF/11_FactoryProgram/main/main.cpp")
        file(REMOVE_RECURSE "${ws_src}")
        file(MAKE_DIRECTORY "${ws_src}")
        execute_process(
            COMMAND git init -q
            WORKING_DIRECTORY "${ws_src}"
            RESULT_VARIABLE _rc)
        if(NOT _rc EQUAL 0)
            message(FATAL_ERROR "git init failed (${_rc})")
        endif()
        execute_process(
            COMMAND git remote add origin https://github.com/waveshareteam/ESP32-S3-Touch-LCD-3.49-V2.git
            WORKING_DIRECTORY "${ws_src}"
            RESULT_VARIABLE _rc)
        if(NOT _rc EQUAL 0)
            message(FATAL_ERROR "git remote add failed (${_rc})")
        endif()
        execute_process(
            COMMAND git sparse-checkout init --cone
            WORKING_DIRECTORY "${ws_src}"
            RESULT_VARIABLE _rc)
        if(NOT _rc EQUAL 0)
            message(FATAL_ERROR "git sparse-checkout init failed (${_rc})")
        endif()
        execute_process(
            COMMAND git sparse-checkout set ESP-IDF/11_FactoryProgram
            WORKING_DIRECTORY "${ws_src}"
            RESULT_VARIABLE _rc)
        if(NOT _rc EQUAL 0)
            message(FATAL_ERROR "git sparse-checkout set failed (${_rc})")
        endif()
        execute_process(
            COMMAND git fetch --depth 1 --filter=blob:none origin "${ws_commit}"
            WORKING_DIRECTORY "${ws_src}"
            RESULT_VARIABLE _rc)
        if(NOT _rc EQUAL 0)
            message(FATAL_ERROR "git fetch upstream Waveshare 3.49 V2 failed (${_rc})")
        endif()
        execute_process(
            COMMAND git checkout -q FETCH_HEAD
            WORKING_DIRECTORY "${ws_src}"
            RESULT_VARIABLE _rc)
        if(NOT _rc EQUAL 0)
            message(FATAL_ERROR "git checkout upstream Waveshare 3.49 V2 failed (${_rc})")
        endif()
        execute_process(
            COMMAND git apply --whitespace=nowarn "${CMAKE_CURRENT_LIST_DIR}/esphub.patch"
            WORKING_DIRECTORY "${ws_src}"
            RESULT_VARIABLE _rc)
        if(NOT _rc EQUAL 0)
            message(FATAL_ERROR "git apply esphub.patch failed (${_rc})")
        endif()
    endif()

    set(fp "${ws_src}/ESP-IDF/11_FactoryProgram")
    set(comp "${fp}/components")

    file(GLOB sensorlib_sources
        "${comp}/SensorLib/src/*.c"
        "${comp}/SensorLib/src/*.cpp"
        "${comp}/SensorLib/src/touch/*.c"
        "${comp}/SensorLib/src/touch/*.cpp"
        "${comp}/SensorLib/src/platform/*.c"
        "${comp}/SensorLib/src/platform/*.cpp"
        "${comp}/SensorLib/src/bosch/*.c"
        "${comp}/SensorLib/src/bosch/*.cpp"
        "${comp}/SensorLib/src/bosch/BMM150/*.c"
        "${comp}/SensorLib/src/bosch/BMM150/*.cpp"
        "${comp}/SensorLib/src/bosch/common/*.c"
        "${comp}/SensorLib/src/bosch/common/*.cpp")

    file(GLOB_RECURSE lvgl_sources "${comp}/lvgl/src/*.c")
    file(GLOB_RECURSE ui_sources "${comp}/ui_bsp/*.c")

    set(sources
        "${fp}/main/main.cpp"
        "${comp}/adc_bsp/adc_bsp.c"
        "${comp}/audio_bsp/user_audio_bsp.c"
        "${comp}/ble_scan_bsp/ble_scan_bsp.c"
        "${comp}/button_bsp/multi_button.c"
        "${comp}/button_bsp/button_bsp.c"
        "${comp}/codec_board/cfg_parse.c"
        "${comp}/codec_board/codec_board.c"
        "${comp}/codec_board/codec_init.c"
        "${comp}/codec_board/dummy_codec.c"
        "${comp}/codec_board/lcd_init.c"
        "${comp}/codec_board/drv/tca9554.c"
        "${comp}/esp_wifi_bsp/esp_wifi_bsp.c"
        "${comp}/i2c_bsp/i2c_bsp.c"
        "${comp}/i2c_equipment/i2c_equipment.cpp"
        "${comp}/lcd_bl_pwm_bsp/lcd_bl_pwm_bsp.c"
        "${comp}/sdcard_bsp/sdcard_bsp.c"
        "${comp}/user_app/user_app.cpp"
        ${sensorlib_sources}
        ${lvgl_sources}
        ${ui_sources})

    set_source_files_properties("${fp}/main/main.cpp"
        PROPERTIES COMPILE_DEFINITIONS "app_main=waveshare_349_v2_factory_main")

    set(include_dirs
        "${CMAKE_CURRENT_LIST_DIR}"
        "${fp}/main"
        "${comp}/SensorLib/src"
        "${comp}/SensorLib/src/REG"
        "${comp}/SensorLib/src/touch"
        "${comp}/SensorLib/src/platform"
        "${comp}/SensorLib/src/bosch"
        "${comp}/SensorLib/src/bosch/firmware"
        "${comp}/SensorLib/src/bosch/BMM150"
        "${comp}/SensorLib/src/bosch/common"
        "${comp}/adc_bsp"
        "${comp}/audio_bsp"
        "${comp}/ble_scan_bsp"
        "${comp}/button_bsp"
        "${comp}/codec_board/include"
        "${comp}/codec_board/drv"
        "${comp}/esp_wifi_bsp"
        "${comp}/i2c_bsp"
        "${comp}/i2c_equipment"
        "${comp}/lcd_bl_pwm_bsp"
        "${comp}/lvgl"
        "${comp}/lvgl/src"
        "${comp}"
        "${comp}/sdcard_bsp"
        "${comp}/ui_bsp/custom"
        "${comp}/ui_bsp/generated"
        "${comp}/ui_bsp/generated/guider_customer_fonts"
        "${comp}/user_app")
endif()

idf_component_register(
    SRCS ${sources}
    PRIV_INCLUDE_DIRS ${include_dirs}
    PRIV_REQUIRES
        eh_agent
        driver
        esp_driver_gpio
        esp_driver_i2c
        esp_driver_i2s
        esp_driver_ledc
        esp_driver_spi
        esp_adc
        esp_lcd
        esp_timer
        esp_wifi
        esp_netif
        esp_event
        nvs_flash
        fatfs
        sdmmc
        bt
        espressif__esp_lcd_axs15231b
        espressif__esp_io_expander_tca9554
        espressif__esp_codec_dev)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE
        LV_CONF_INCLUDE_SIMPLE
        LV_KCONFIG_IGNORE
        CONFIG_SENSORLIB_ESP_IDF_NEW_API=1)
    target_compile_options(${COMPONENT_LIB} PRIVATE
        -Wno-error=format
        -Wno-error=format-truncation
        -Wno-error=format-security
        -Wno-error=deprecated-declarations
        -Wno-error=unused-variable
        -Wno-error=unused-but-set-variable
        -Wno-error=missing-field-initializers
        -Wno-error=sign-compare
        -Wno-error=switch
        -Wno-error=pointer-sign)
    target_add_binary_data(${COMPONENT_LIB} "${comp}/codec_board/board_cfg.txt" TEXT)
endif()
