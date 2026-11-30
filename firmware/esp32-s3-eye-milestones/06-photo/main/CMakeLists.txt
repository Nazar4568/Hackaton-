idf_component_register(SRCS "main.cpp" "eye_display.cpp" "connectivity.cpp" "room_check.cpp"
                            "audio_monitor.cpp" "audio_analysis.cpp"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES esp_timer esp32-camera esp_driver_gpio esp_driver_spi esp_driver_i2s
                                     esp_lcd esp_rom esp_wifi esp_event esp_netif nvs_flash mqtt json lwip mbedtls)

idf_component_get_property(json_lib json COMPONENT_LIB)
target_compile_definitions(${json_lib} PRIVATE CJSON_NESTING_LIMIT=16)
target_compile_definitions(${COMPONENT_LIB} PRIVATE EYE_FW_VERSION="${PROJECT_VER}")

# Track adding, editing and removing the local credentials in incremental builds.
file(GLOB local_secrets CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/secrets.h")
if(NOT local_secrets)
    set(local_secrets "${CMAKE_CURRENT_SOURCE_DIR}/secrets.h.example")
endif()
configure_file("${local_secrets}" "${CMAKE_CURRENT_BINARY_DIR}/eye_secrets.h" COPYONLY)
target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

set(EYE_MQTT_IPV4_OVERRIDE "" CACHE STRING "Temporary literal IPv4 address for the MQTT broker")
if(NOT EYE_MQTT_IPV4_OVERRIDE STREQUAL "")
    if(NOT EYE_MQTT_IPV4_OVERRIDE MATCHES "^[0-9]+[.][0-9]+[.][0-9]+[.][0-9]+$")
        message(FATAL_ERROR "EYE_MQTT_IPV4_OVERRIDE must be a literal IPv4 address")
    endif()
    set_property(SOURCE connectivity.cpp APPEND PROPERTY COMPILE_DEFINITIONS
                 EYE_MQTT_IPV4_OVERRIDE="${EYE_MQTT_IPV4_OVERRIDE}")
endif()
