cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(smart_watch_os)

target_include_directories(app PRIVATE
	src
	../lib/spi_bridge_proto/include
	${ZEPHYR_NRF_MODULE_DIR}/samples/pmic/native/npm13xx_fuel_gauge/src
)

target_sources(app PRIVATE
	src/main.c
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
	src/managers/sensor_mgr.c
	src/managers/stm32_mgr.c
	src/ui/gfx.c
	src/ui/fonts.c
	src/ui/status_bar.c
	src/app_mgr/app_mgr.c
	src/watch_apps/watchface_app.c
	src/watch_apps/cube_3d_app.c
	src/watch_apps/settings_app.c
	src/watch_apps/sensors_app.c
)

zephyr_linker_sources(SECTIONS watch_apps.ld)
