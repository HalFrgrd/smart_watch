cmake_minimum_required(VERSION 3.20.0)
unset(CONFIG_MBEDTLS_CONFIG_FILE CACHE)
unset(CONFIG_TF_PSA_CRYPTO_CONFIG_FILE CACHE)
unset(CONFIG_TF_PSA_CRYPTO_USER_CONFIG_FILE CACHE)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(smart_watch_os)

set(SW_BUILD_INFO_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(SW_BUILD_INFO_H   "${SW_BUILD_INFO_DIR}/sw_build_info.h")

# Generate initial header during CMake configure, then refresh on every build (`ninja` / `west build`)
execute_process(
	COMMAND ${CMAKE_COMMAND}
		-DSRC_DIR=${CMAKE_CURRENT_SOURCE_DIR}
		-DOUT_FILE=${SW_BUILD_INFO_H}
		-P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/gen_build_info.cmake
)

add_custom_target(sw_build_info_gen ALL
	COMMAND ${CMAKE_COMMAND}
		-DSRC_DIR=${CMAKE_CURRENT_SOURCE_DIR}
		-DOUT_FILE=${SW_BUILD_INFO_H}
		-P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/gen_build_info.cmake
	BYPRODUCTS ${SW_BUILD_INFO_H}
	COMMENT "Refreshing firmware git hash and build timestamp"
)
add_dependencies(app sw_build_info_gen)

target_include_directories(app PRIVATE
	src
	${SW_BUILD_INFO_DIR}
	../../lib/hssf/c
	../lib/spi_bridge_proto/include
	${ZEPHYR_NRF_MODULE_DIR}/samples/pmic/native/npm13xx_fuel_gauge/src
)

target_sources(app PRIVATE
	src/main.c
	src/build_info.c
	src/events/watch_events.c
	src/hal/lpm013m126a.c
	src/hal/ws2812_nrf54.c
	src/hal/imu_mag_ll.c
	src/managers/power_mgr.c
	src/managers/time_mgr.c
	src/managers/input_mgr.c
	src/managers/feedback_mgr.c
	src/managers/flash_log.c
	src/managers/ble_mgr.c
	src/managers/hr_mgr.c
	src/managers/sports_mgr.c
	src/managers/sensor_mgr.c
	src/managers/stm32_mgr.c
	src/ui/gfx.c
	src/ui/fonts.c
	src/ui/status_bar.c
	src/ui/notif_popup.c
	src/ui/night_moon_view.c
	src/app_mgr/app_mgr.c
	src/watch_apps/watchface_app.c
	src/watch_apps/weather_app.c
	src/watch_apps/cube_3d_app.c
	src/watch_apps/sports_app.c
	src/watch_apps/tunes_app.c
	src/watch_apps/media_app.c
	src/watch_apps/settings_app.c
	src/watch_apps/sensors_app.c
)

zephyr_linker_sources(SECTIONS watch_apps.ld)
