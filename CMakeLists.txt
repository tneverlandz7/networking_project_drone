cmake_minimum_required(VERSION 3.16)

# 首次配置时生成空白的本机设置。重新构建或切换目标不会覆盖已经填写的文件。
if(NOT EXISTS "${CMAKE_CURRENT_LIST_DIR}/main/secrets.h")
    configure_file("${CMAKE_CURRENT_LIST_DIR}/main/secrets.example.h"
                   "${CMAKE_CURRENT_LIST_DIR}/main/secrets.h" COPYONLY)
endif()

# ESP-IDF 自动查找本工程的 components 目录。
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
project(cw1_study)
if(IDF_VERSION_MAJOR GREATER_EQUAL 6)
    # GCC 15 diagnoses hidden inherited overloads in RadioLib 7.3.
    idf_component_get_property(cw_radio_lib radiolib COMPONENT_LIB)
    target_compile_options(${cw_radio_lib} PUBLIC -Wno-error=overloaded-virtual)
endif()
