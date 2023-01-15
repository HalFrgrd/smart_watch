# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

set(SHIELD ls010b7dh04)
if(DEFINED CONFIG_DEBUG_OPTIMIZATIONS)
    set(CONF_FILE "prj_common.conf prj_debug.conf")
else()
    set(CONF_FILE "prj_common.conf prj_release.conf")
endif()

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(smart_watch_nrf_firmware)

add_definitions(-DLV_LVGL_H_INCLUDE_SIMPLE)

FILE(GLOB app_sources src/*.c src/fonts/*.c)
target_sources(app PRIVATE ${app_sources})

zephyr_library_include_directories(${ZEPHYR_BASE}/samples/bluetooth)
