/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Firmware Build Metadata (auto-refreshed on every build via cmake/gen_build_info.cmake)
 */

#include "build_info.h"
#include "sw_build_info.h"

#ifndef SW_GIT_HASH
#define SW_GIT_HASH "nogit0"
#endif

#ifndef SW_BUILD_TIME
#define SW_BUILD_TIME "UNKNOWN"
#endif

const char *build_info_git_hash(void)
{
	return SW_GIT_HASH;
}

const char *build_info_build_time(void)
{
	return SW_BUILD_TIME;
}
