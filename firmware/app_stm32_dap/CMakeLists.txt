cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(app_stm32_dap)

target_include_directories(app PRIVATE
	../lib/spi_bridge_proto/include
)

target_sources(app PRIVATE
	src/main.c
	src/cmsis_dap_v2.c
)
