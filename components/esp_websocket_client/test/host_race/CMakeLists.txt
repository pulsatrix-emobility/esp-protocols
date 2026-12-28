# Host (Linux target) race test for esp_websocket_client, built with a sanitizer. See README.md.
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
get_filename_component(P "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
set(EXTRA_COMPONENT_DIRS ${P}/components/esp_websocket_client
    ${P}/common_components/linux_compat/esp_timer ${P}/common_components/linux_compat/freertos
    $ENV{IDF_PATH}/examples/protocols/linux_stubs/esp_stubs)
set(COMPONENTS main)
set(SAN "-fsanitize=address" CACHE STRING "sanitizer flags")
idf_build_set_property(COMPILE_OPTIONS "${SAN};-g;-U_FORTIFY_SOURCE;-D_FORTIFY_SOURCE=0" APPEND)
project(host_race)
target_link_options(${CMAKE_PROJECT_NAME}.elf PRIVATE "${SAN}")
