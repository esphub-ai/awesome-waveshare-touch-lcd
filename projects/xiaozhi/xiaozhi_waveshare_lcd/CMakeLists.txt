# Build upstream 78/xiaozhi-esp32 for Waveshare ESP32-S3 Touch LCD boards from immutable source.
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    include(FetchContent)
    FetchContent_Declare(xiaozhi_src
        URL https://codeload.github.com/78/xiaozhi-esp32/tar.gz/9f0dafb2b802bcefcda95ade15c1da41d1f91e27
        URL_HASH SHA256=6e890ebde0f164c978a037538fcc34571489d48e0841357bd9a3632bff918a81
        PATCH_COMMAND git apply --no-index --whitespace=nowarn "${CMAKE_CURRENT_LIST_DIR}/esphub.patch")
    FetchContent_GetProperties(xiaozhi_src)
    if(NOT xiaozhi_src_POPULATED)
        FetchContent_Populate(xiaozhi_src)
    endif()

    set(_eh_board_id "$ENV{EH_BOARD_ID}")
    if(NOT _eh_board_id AND DEFINED EH_BOARD_ID)
        set(_eh_board_id "${EH_BOARD_ID}")
    endif()

    set(BOARD_USES_CAMERA OFF)
    set(BOARD_EXTRA_DEFS "")
    set(TEXT_FONT_BPP 4)
    set(DEFAULT_EMOJI_COLLECTION noto-color-emoji_64)

    if(_eh_board_id STREQUAL "waveshare/esp32-s3-touch-lcd-3-49")
        set(BOARD_TYPE "esp32-s3-touch-lcd-3.49-v2")
        set(TEXT_FONT_SIZE 30)
    elseif(_eh_board_id STREQUAL "waveshare/esp32-s3-touch-lcd-3-5")
        set(BOARD_TYPE "esp32-s3-touch-lcd-3.5")
        set(TEXT_FONT_SIZE 20)
        set(BOARD_USES_CAMERA ON)
    elseif(_eh_board_id STREQUAL "waveshare/esp32-s3-touch-lcd-3-5b")
        set(BOARD_TYPE "esp32-s3-touch-lcd-3.5b")
        set(TEXT_FONT_SIZE 16)
        set(DEFAULT_EMOJI_COLLECTION noto-color-emoji_32)
        set(BOARD_USES_CAMERA ON)
    elseif(_eh_board_id STREQUAL "waveshare/esp32-s3-touch-lcd-1-85")
        set(BOARD_TYPE "esp32-s3-touch-lcd-1.85")
        set(TEXT_FONT_SIZE 16)
    elseif(_eh_board_id STREQUAL "waveshare/esp32-s3-touch-lcd-1-85b")
        set(BOARD_TYPE "esp32-s3-touch-lcd-1.85b")
        set(TEXT_FONT_SIZE 16)
    elseif(_eh_board_id STREQUAL "waveshare/esp32-s3-touch-lcd-1-85c")
        set(BOARD_TYPE "esp32-s3-touch-lcd-1.85c")
        set(TEXT_FONT_SIZE 16)
        set(BOARD_EXTRA_DEFS "CONFIG_VERSION_2_0=1")
    elseif(_eh_board_id STREQUAL "waveshare/esp32-s3-touch-lcd-1-46")
        set(BOARD_TYPE "esp32-s3-touch-lcd-1.46")
        set(TEXT_FONT_SIZE 16)
    elseif(_eh_board_id STREQUAL "waveshare/esp32-s3-touch-lcd-1-54")
        set(BOARD_TYPE "esp32-s3-touch-lcd-1.54")
        set(TEXT_FONT_SIZE 20)
    elseif(_eh_board_id STREQUAL "waveshare/esp32-s3-touch-lcd-1-83")
        set(BOARD_TYPE "esp32-s3-touch-lcd-1.83")
        set(TEXT_FONT_SIZE 16)
    elseif(_eh_board_id STREQUAL "waveshare/esp32-s3-touch-lcd-4-3c")
        set(BOARD_TYPE "esp32-s3-touch-lcd-4.3c")
        set(TEXT_FONT_SIZE 30)
    elseif(_eh_board_id STREQUAL "waveshare/esp32-s3-touch-lcd-4b")
        set(BOARD_TYPE "esp32-s3-touch-lcd-4b")
        set(TEXT_FONT_SIZE 30)
    elseif(_eh_board_id STREQUAL "waveshare/esp32-s3-touch-lcd-7c-box")
        set(BOARD_TYPE "esp32-s3-touch-lcd-7c")
        set(TEXT_FONT_SIZE 30)
    else()
        message(FATAL_ERROR "Unsupported Waveshare Xiaozhi board: ${_eh_board_id}")
    endif()

    set(demo "${xiaozhi_src_SOURCE_DIR}/main")
    set(BOARD_DIR "waveshare/${BOARD_TYPE}")
    set(BOARD_NAME "${BOARD_TYPE}")
    set(BOARD_MANUFACTURER "waveshare")
    set(BUILTIN_TEXT_FONT "font_noto_sans_basic_${TEXT_FONT_SIZE}_${TEXT_FONT_BPP}")
    set(BUILTIN_ICON_FONT "font_material_symbols_${TEXT_FONT_SIZE}_${TEXT_FONT_BPP}")

    if(CONFIG_LANGUAGE_ZH_TW)
        set(LANG_DIR "zh-TW")
    elseif(CONFIG_LANGUAGE_EN_US)
        set(LANG_DIR "en-US")
    elseif(CONFIG_LANGUAGE_JA_JP)
        set(LANG_DIR "ja-JP")
    else()
        set(LANG_DIR "zh-CN")
    endif()

    set(LANG_HEADER "${demo}/assets/lang_config.h")
    execute_process(
        COMMAND python3 "${xiaozhi_src_SOURCE_DIR}/scripts/gen_lang.py"
                --language "${LANG_DIR}"
                --output "${LANG_HEADER}"
        RESULT_VARIABLE gen_lang_result
    )
    if(NOT gen_lang_result EQUAL 0)
        message(FATAL_ERROR "Failed to generate ${LANG_HEADER} for ${LANG_DIR}")
    endif()

    file(GLOB lang_sounds "${demo}/assets/locales/${LANG_DIR}/*.ogg")
    if(NOT LANG_DIR STREQUAL "en-US")
        file(GLOB en_us_sounds "${demo}/assets/locales/en-US/*.ogg")
        set(existing_names "")
        foreach(sound_file ${lang_sounds})
            get_filename_component(fname ${sound_file} NAME)
            list(APPEND existing_names ${fname})
        endforeach()
        foreach(en_sound ${en_us_sounds})
            get_filename_component(fname ${en_sound} NAME)
            if(NOT ${fname} IN_LIST existing_names)
                list(APPEND lang_sounds ${en_sound})
            endif()
        endforeach()
    endif()
    file(GLOB common_sounds "${demo}/assets/common/*.ogg")

    file(GLOB board_sources
        "${demo}/boards/${BOARD_DIR}/*.cc"
        "${demo}/boards/${BOARD_DIR}/*.c"
    )

    set(sources
        "${demo}/audio/audio_codec.cc"
        "${demo}/audio/audio_debugger.cc"
        "${demo}/audio/audio_service.cc"
        "${demo}/audio/demuxer/ogg_demuxer.cc"
        "${demo}/audio/codecs/no_audio_codec.cc"
        "${demo}/audio/codecs/box_audio_codec.cc"
        "${demo}/audio/codecs/es8311_audio_codec.cc"
        "${demo}/audio/codecs/dummy_audio_codec.cc"
        "${demo}/audio/engines/afe_audio_engine.cc"
        "${demo}/audio/wake_words/custom_wake_word.cc"
        "${demo}/audio/wake_words/wake_word_audio_cache.cc"
        "${demo}/notify/notify_player.cc"
        "${demo}/led/single_led.cc"
        "${demo}/display/display.cc"
        "${demo}/display/text_glyph.cc"
        "${demo}/display/lcd_display.cc"
        "${demo}/display/lvgl_display/lvgl_display.cc"
        "${demo}/display/lvgl_display/emoji_collection.cc"
        "${demo}/display/lvgl_display/lvgl_theme.cc"
        "${demo}/display/lvgl_display/lvgl_font.cc"
        "${demo}/display/lvgl_display/dynamic_glyph_cache.cc"
        "${demo}/display/lvgl_display/lvgl_image.cc"
        "${demo}/display/lvgl_display/gif/lvgl_gif.cc"
        "${demo}/display/lvgl_display/gif/gifdec.c"
        "${demo}/display/lvgl_display/jpg/image_to_jpeg.cpp"
        "${demo}/display/lvgl_display/jpg/jpeg_to_image.c"
        "${demo}/protocols/protocol.cc"
        "${demo}/protocols/text_glyph_payload.cc"
        "${demo}/protocols/mqtt_protocol.cc"
        "${demo}/protocols/websocket_protocol.cc"
        "${demo}/mcp_server.cc"
        "${demo}/mcp_tools.cc"
        "${demo}/system_info.cc"
        "${demo}/application.cc"
        "${demo}/ota.cc"
        "${demo}/settings.cc"
        "${demo}/device_state_machine.cc"
        "${demo}/assets.cc"
        "${demo}/main.cc"
        "${demo}/boards/common/board.cc"
        "${demo}/boards/common/wifi_board.cc"
        "${demo}/boards/common/portal_settings.cc"
        "${demo}/boards/common/backlight.cc"
        "${demo}/boards/common/button.cc"
        "${demo}/boards/common/i2c_device.cc"
        "${demo}/boards/common/axp2101.cc"
        "${demo}/boards/common/power_save_timer.cc"
        "${demo}/boards/common/press_to_talk_mcp_tool.cc"
        "${demo}/boards/common/sleep_timer.cc"
        "${demo}/boards/common/system_reset.cc"
        ${board_sources}
    )
    if(BOARD_USES_CAMERA)
        list(APPEND sources "${demo}/boards/common/esp_video.cc")
    endif()

    set_source_files_properties("${demo}/main.cc" PROPERTIES COMPILE_DEFINITIONS "app_main=xiaozhi_main")
    set(includes
        "${demo}"
        "${demo}/display"
        "${demo}/display/lvgl_display"
        "${demo}/display/lvgl_display/jpg"
        "${demo}/audio"
        "${demo}/audio/demuxer"
        "${demo}/protocols"
        "${demo}/boards/common"
        "${demo}/boards/${BOARD_DIR}"
    )
endif()

idf_component_register(
    SRCS ${sources}
    EMBED_FILES ${lang_sounds} ${common_sounds}
    PRIV_INCLUDE_DIRS ${includes}
    PRIV_REQUIRES eh_agent driver esp_wifi esp_netif esp_event esp_http_client esp_http_server
        esp-tls esp_timer esp_lcd esp_psram esp_pm esp_partition esp_app_format app_update
        efuse mbedtls json nvs_flash fatfs spi_flash pthread http_parser esp_adc console
        esp_driver_usb_serial_jtag
    WHOLE_ARCHIVE
)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_compile_options(${COMPONENT_LIB} PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++23>
        -Wno-missing-field-initializers)
    target_compile_definitions(${COMPONENT_LIB}
        PRIVATE BOARD_TYPE=\"${BOARD_TYPE}\" BOARD_NAME=\"${BOARD_NAME}\"
        PRIVATE BOARD_MANUFACTURER=\"${BOARD_MANUFACTURER}\"
        PRIVATE BUILTIN_TEXT_FONT=${BUILTIN_TEXT_FONT} BUILTIN_ICON_FONT=${BUILTIN_ICON_FONT}
        PRIVATE TEXT_FONT_SIZE=${TEXT_FONT_SIZE} TEXT_FONT_BPP=${TEXT_FONT_BPP})
    if(BOARD_EXTRA_DEFS)
        target_compile_definitions(${COMPONENT_LIB} PRIVATE ${BOARD_EXTRA_DEFS})
    endif()

    idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
    if(lvgl_lib)
        target_include_directories(${lvgl_lib} PRIVATE "${demo}/display")
        if(CONFIG_SPIRAM)
            target_compile_definitions(${lvgl_lib} PRIVATE
                "LV_MEM_POOL_INCLUDE=\"lvgl_psram_pool.h\"")
        endif()
    endif()

    if(CONFIG_FLASH_DEFAULT_ASSETS)
        idf_build_get_property(build_components BUILD_COMPONENTS)
        idf_build_get_property(sdkconfig_path SDKCONFIG)
        set(esp_sr_model_path "")
        set(noto_fonts_path "")
        foreach(comp ${build_components})
            if(comp MATCHES "espressif__esp-sr")
                idf_component_get_property(_sr_dir ${comp} COMPONENT_DIR)
                set(esp_sr_model_path "${_sr_dir}/model")
            elseif(comp MATCHES "xiaozhi-fonts")
                idf_component_get_property(noto_fonts_path ${comp} COMPONENT_DIR)
            endif()
        endforeach()

        partition_table_get_partition_info(assets_size "--partition-name assets" "size")
        partition_table_get_partition_info(assets_offset "--partition-name assets" "offset")
        if(assets_size AND assets_offset)
            set(generated_assets_bin "${CMAKE_BINARY_DIR}/generated_assets.bin")
            add_custom_command(
                OUTPUT "${generated_assets_bin}"
                COMMAND python3 "${xiaozhi_src_SOURCE_DIR}/scripts/build_default_assets.py"
                        --sdkconfig "${sdkconfig_path}"
                        --builtin_text_font "${BUILTIN_TEXT_FONT}"
                        --emoji_collection "${DEFAULT_EMOJI_COLLECTION}"
                        --esp_sr_model_path "${esp_sr_model_path}"
                        --noto_fonts_path "${noto_fonts_path}"
                        --max_size "${assets_size}"
                        --output "${generated_assets_bin}"
                DEPENDS "${sdkconfig_path}" "${xiaozhi_src_SOURCE_DIR}/scripts/build_default_assets.py"
                COMMENT "Building Xiaozhi default assets.bin"
                VERBATIM
            )
            add_custom_target(xiaozhi_default_assets ALL DEPENDS "${generated_assets_bin}")
            esptool_py_flash_to_partition(flash "assets" "${generated_assets_bin}")
            add_dependencies(flash xiaozhi_default_assets)
        endif()
    endif()
endif()
