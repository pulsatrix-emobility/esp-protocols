# Calls esp_websocket_client_error() from two threads at once. See ../README.md.
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
get_filename_component(P "${CMAKE_CURRENT_LIST_DIR}/../../../../.." ABSOLUTE)
set(EXTRA_COMPONENT_DIRS ${P}/common_components/linux_compat/esp_timer ${P}/common_components/linux_compat/freertos
    $ENV{IDF_PATH}/examples/protocols/linux_stubs/esp_stubs)
set(COMPONENTS main)
set(SAN "-fsanitize=address" CACHE STRING "sanitizer flags")
idf_build_set_property(COMPILE_OPTIONS "${SAN};-g" APPEND)
project(host_race_errormsg)
target_link_options(${CMAKE_PROJECT_NAME}.elf PRIVATE "${SAN}")
