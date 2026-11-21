cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(smart_watch_bringup)

target_sources(app PRIVATE
	src/main.c
	src/cube_demo.c
	src/lpm013m126a.c
	src/ws2812_nrf54.c
)
