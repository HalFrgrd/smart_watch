/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Firmware Build Metadata (Git Hash & Wall-Clock Build Timestamp)
 */

#ifndef SMARTWATCH_BUILD_INFO_H_
#define SMARTWATCH_BUILD_INFO_H_

/* 6-char short git SHA (with `*` suffix if built from dirty tracked working tree) */
const char *build_info_git_hash(void);

/* Build timestamp formatted as `YYYY-MM-DD HH:MM` */
const char *build_info_build_time(void);

#endif /* SMARTWATCH_BUILD_INFO_H_ */
