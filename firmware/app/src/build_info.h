/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Firmware Build & Optional Flash-Time Metadata
 */

#ifndef SMARTWATCH_BUILD_INFO_H_
#define SMARTWATCH_BUILD_INFO_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* 6-char short git SHA (with `*` suffix if built from dirty tracked working tree) */
const char *build_info_git_hash(void);

/* Build timestamp formatted as `YYYY-MM-DD HH:MM` */
const char *build_info_build_time(void);

/*
 * Optional flash timestamp stamped into `.rodata` (`sw_flash_stamp_rec`) right
 * before `probe-rs` flashing via `tools/flash.sh`.
 * Returns false / `"---"` when flashed with bare `probe-rs` without stamping.
 */
bool build_info_has_flash_time(void);
uint32_t build_info_flash_unix_s(void);
void build_info_flash_time_str(char *out, size_t cap);

#endif /* SMARTWATCH_BUILD_INFO_H_ */
