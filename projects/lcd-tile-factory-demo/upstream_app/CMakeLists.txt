set(sources)
set(include_dirs)
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set(entry "${WAVESHARE_FACTORY_SOURCE}/main/main.c")
    list(APPEND sources "${entry}" "scan.c")
    list(APPEND include_dirs "${WAVESHARE_FACTORY_SOURCE}/main")
    if(EXISTS "${WAVESHARE_FACTORY_SOURCE}/main/lv_fs_port.c")
        list(APPEND sources "${WAVESHARE_FACTORY_SOURCE}/main/lv_fs_port.c")
    endif()
    set_source_files_properties("${entry}" PROPERTIES COMPILE_DEFINITIONS "app_main=waveshare_factory_main")
endif()

idf_component_register(SRCS ${sources} PRIV_INCLUDE_DIRS ${include_dirs}
    PRIV_REQUIRES lvgl_ui esp_bsp espressif__button espressif__esp_lvgl_port nvs_flash esp_netif eh_agent)
