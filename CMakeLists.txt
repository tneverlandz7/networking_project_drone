cmake_minimum_required(VERSION 3.22)

set(IDF_TARGET "esp32" CACHE STRING "ESP-IDF target")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
project(comp0221_cw1)

# GCC 15 reports hidden base overloads in RadioLib 7.3 headers.
idf_component_get_property(radio_library jgromes__radiolib COMPONENT_LIB)
target_compile_options(${radio_library} PRIVATE -Wno-error=overloaded-virtual)
target_compile_options(${radio_library} INTERFACE -Wno-error=overloaded-virtual)
