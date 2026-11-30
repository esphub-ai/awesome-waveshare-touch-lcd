include(FetchContent)

if(EH_BOARD_ID STREQUAL "waveshare/esp32-s3-touch-lcd-1-85b")
    set(upstream_url "https://codeload.github.com/waveshareteam/ESP32-S3-Touch-LCD-1.85B/tar.gz/5a98b8da1948340c07032a408ac0d93c47ca558f")
    set(upstream_sha256 "d227cec91ef5df4b90cfeaaf93a5535411f2e02f04148e45e4240e1ef3f128e0")
    set(upstream_patch "1-85b/esphub.patch")
else()
    message(FATAL_ERROR "Unsupported Waveshare factory board: ${EH_BOARD_ID}")
endif()

FetchContent_Declare(waveshare_factory_src
    URL "${upstream_url}"
    URL_HASH "SHA256=${upstream_sha256}"
    DOWNLOAD_NO_EXTRACT TRUE
    # The 1.85B archive contains unrelated Arduino paths which libarchive cannot
    # extract on Linux. Unpack only the pinned native factory subtree.
    PATCH_COMMAND tar -xzf "<DOWNLOADED_FILE>" --strip-components=1 --wildcards "*/examples/factory/*"
    COMMAND git apply --no-index --whitespace=nowarn "${EH_PROJECT_DIR}/patches/${upstream_patch}"
    SOURCE_SUBDIR esphub-fetch-only)
FetchContent_MakeAvailable(waveshare_factory_src)

set(waveshare_factory_dir "${waveshare_factory_src_SOURCE_DIR}/examples/factory")
set(waveshare_factory_component "${CMAKE_BINARY_DIR}/waveshare_factory")
# Give the vendor main component its own IDF name alongside EspHub's entrypoint.
if(NOT EXISTS "${waveshare_factory_component}/CMakeLists.txt")
    file(CREATE_LINK "${waveshare_factory_dir}/main" "${waveshare_factory_component}" SYMBOLIC)
endif()
list(APPEND EXTRA_COMPONENT_DIRS "${waveshare_factory_dir}/components" "${waveshare_factory_component}")

file(STRINGS "${waveshare_factory_dir}/sdkconfig.defaults" waveshare_defaults)
list(FILTER waveshare_defaults EXCLUDE REGEX "^CONFIG_(PARTITION_TABLE_|ESPTOOLPY_FLASHSIZE)")
list(JOIN waveshare_defaults "\n" waveshare_defaults)
set(waveshare_defaults_path "${CMAKE_BINARY_DIR}/waveshare.sdkconfig.defaults")
file(CONFIGURE OUTPUT "${waveshare_defaults_path}" CONTENT "${waveshare_defaults}\n" @ONLY)
set(SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_SOURCE_DIR}/sdkconfig.defaults;${waveshare_defaults_path}")

# The upstream project registers only the font used by the AI Chats app after
# the ESP-IDF project call. Keep the same optimization in the EspHub build.
function(waveshare_factory_fonts)
    idf_component_get_property(font_lib 78__xiaozhi-fonts COMPONENT_LIB)
    idf_component_get_property(font_dir 78__xiaozhi-fonts COMPONENT_DIR)
    set_property(TARGET ${font_lib} PROPERTY SOURCES "${font_dir}/src/font_puhui_16_4.c")
endfunction()
cmake_language(DEFER CALL waveshare_factory_fonts)
