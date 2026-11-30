set(sources)
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    if(CONFIG_LV_USE_LIBJPEG_TURBO OR CONFIG_LV_USE_LIBPNG OR CONFIG_LV_USE_LZ4)
        message(FATAL_ERROR "Keep LVGL 9 decoder compatibility flags disabled when building LVGL 8.4.")
    endif()
    set(entry "${WAVESHARE_PHONE_SOURCE}/main/main.cpp")
    list(APPEND sources "${entry}")
    set_source_files_properties("${entry}" PROPERTIES COMPILE_DEFINITIONS "app_main=waveshare_phone_main")
endif()

idf_component_register(SRCS ${sources}
    PRIV_REQUIRES apps can espressif__esp-brookesia waveshare__esp32_s3_touch_lcd_4 esp_driver_uart esp_driver_gpio)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
    idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
    target_compile_options(${lvgl_lib} PRIVATE -Wno-error=attributes)
    idf_component_get_property(phone_lib espressif__esp-brookesia COMPONENT_LIB)
    target_compile_options(${phone_lib} PUBLIC
        "-DESP_BROOKESIA_MEMORY_CUSTOM_MALLOC(x)=heap_caps_aligned_alloc(1, x, MALLOC_CAP_SPIRAM)"
        "-DESP_BROOKESIA_MEMORY_CUSTOM_FREE=free")
endif()
