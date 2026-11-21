/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Firmware Build Metadata + ELF-Patchable Flash Timestamp Record
 */

#include "build_info.h"
#include "sw_build_info.h"

#include <stdio.h>
#include <string.h>

#ifndef SW_GIT_HASH
#define SW_GIT_HASH "nogit0"
#endif

#ifndef SW_BUILD_TIME
#define SW_BUILD_TIME "UNKNOWN"
#endif

/*
 * Lives in `.rodata` (internal RRAM, 0 bytes SRAM).
 * Marked non-static `const volatile` + `used` so the compiler always emits real
 * RRAM loads (never constant-folding to 0) and retains the symbol in `zephyr.elf`.
 * `tools/flash.sh` locates `SW13_FLASH_STAMP` in a temp copy of `zephyr.elf` and
 * writes `flashed_unix_s` + `flashed_str` right before invoking `probe-rs`.
 */
struct sw_flash_stamp {
	uint8_t  magic[16];
	uint32_t flashed_unix_s;
	char     flashed_str[20];
};

const volatile struct sw_flash_stamp sw_flash_stamp_rec
	__attribute__((used, aligned(4))) = {
	.magic = { 'S', 'W', '1', '3', '_', 'F', 'L', 'A',
		   'S', 'H', '_', 'S', 'T', 'A', 'M', 'P' },
	.flashed_unix_s = 0U,
	.flashed_str = { 0 },
};

const char *build_info_git_hash(void)
{
	return SW_GIT_HASH;
}

const char *build_info_build_time(void)
{
	return SW_BUILD_TIME;
}

bool build_info_has_flash_time(void)
{
	return (sw_flash_stamp_rec.flashed_unix_s != 0U &&
		sw_flash_stamp_rec.flashed_str[0] != '\0');
}

uint32_t build_info_flash_unix_s(void)
{
	return sw_flash_stamp_rec.flashed_unix_s;
}

void build_info_flash_time_str(char *out, size_t cap)
{
	if (out == NULL || cap == 0U) {
		return;
	}
	if (!build_info_has_flash_time()) {
		snprintf(out, cap, "---");
		return;
	}

	size_t max_copy = sizeof(sw_flash_stamp_rec.flashed_str) - 1U;

	if (max_copy >= cap) {
		max_copy = cap - 1U;
	}

	size_t i = 0U;

	for (; i < max_copy; i++) {
		char c = sw_flash_stamp_rec.flashed_str[i];

		if (c == '\0') {
			break;
		}
		out[i] = c;
	}
	out[i] = '\0';
}
