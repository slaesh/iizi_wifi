file(GLOB_RECURSE app_sources
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
)

if(CMAKE_PROJECT_NAME STREQUAL "iizi_wifi" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../examples/basic/basic.cpp")
    list(APPEND app_sources "${CMAKE_CURRENT_SOURCE_DIR}/../examples/basic/basic.cpp")
endif()

idf_component_register(
    SRCS ${app_sources}
    INCLUDE_DIRS "."
    REQUIRES esp_wifi esp_netif esp_event esp_http_server esp_http_client app_update spi_flash nvs_flash esp_timer lwip
)
