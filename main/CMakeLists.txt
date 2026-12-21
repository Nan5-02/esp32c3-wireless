file(GLOB_RECURSE MAIN_SOURCES 
    "${CMAKE_CURRENT_LIST_DIR}/*.c"
    "${CMAKE_CURRENT_LIST_DIR}/*.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/*.cc"
    "${CMAKE_CURRENT_LIST_DIR}/*.S"
)

file(GLOB_RECURSE MAIN_HEADERS 
    "${CMAKE_CURRENT_LIST_DIR}/*.h"
    "${CMAKE_CURRENT_LIST_DIR}/*.hpp"
)

set(MAIN_INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}")

foreach(header ${MAIN_HEADERS})
    get_filename_component(header_dir "${header}" DIRECTORY)
    list(APPEND MAIN_INCLUDE_DIRS "${header_dir}")
endforeach()

list(REMOVE_DUPLICATES MAIN_INCLUDE_DIRS)

idf_component_register(
    SRCS ${MAIN_SOURCES}
    INCLUDE_DIRS ${MAIN_INCLUDE_DIRS}
    EMBED_FILES "core/wifi/webserver_v2.html"
    PRIV_REQUIRES heap spi_flash nvs_flash esp_wifi esp_event esp_netif esp_http_server esp_driver_uart bt
)

#EMBED_FILES "core/wifi/webserver.html" 
#CMake 在编译固件时读取该 HTML 文件，把文件内容原样放入 ESP32 的程序镜像和固件中