idf_component_register(SRCS "netdiag.c"
                       PRIV_REQUIRES esp_wifi esp_event esp_netif esp_timer lwip mqtt nvs_flash)

file(GLOB local_secrets CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/secrets.h")
if(local_secrets)
    set(config_header "${local_secrets}")
else()
    set(config_header "${CMAKE_CURRENT_SOURCE_DIR}/secrets.h.example")
endif()
configure_file("${config_header}" "${CMAKE_CURRENT_BINARY_DIR}/eye_secrets.h" COPYONLY)
target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
