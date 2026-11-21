/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * 16 MB External NOR Flash Variable-Length Circular Sensor Logger (U6 W25Q512JVEIQ)
 *
 * 64 MB W25Q512JV Partition Map:
 *   - 0x00000000 .. 0x00FFFFFF (16 MB) : Variable-length framed circular log
 *   - 0x01000000 .. 0x02FFFFFF (32 MB) : Reserved for USB Mass Storage (MSC) flash drive
 *   - 0x03000000 .. 0x03FFFFFF (16 MB) : Reserved / free for future use
 *
 * Variable-Length Record Wire Format (never crosses a 4 KB erase sector boundary):
 *   [0]        uint8_t  magic       = 0xA5 (erased flash = 0xFF)
 *   [1]        uint8_t  schema_ver  = 1 (SENSOR), 2 (TIME_ANCHOR), 250 (SCHEMA_DESC), ...
 *   [2]        uint8_t  payload_len = 0..240 bytes
 *   [3]        uint8_t  flags       = time_src[1:0] | env_valid[2] | vbus[3]
 *   [4..4+L-1] uint8_t  payload[L]  (variable length — future schemas can be any size!)
 *   [4+L..5+L] uint16_t crc16       = CRC-16/CCITT-FALSE over bytes [0..4+L-1]
 */

#ifndef SMARTWATCH_MANAGERS_FLASH_LOG_H_
#define SMARTWATCH_MANAGERS_FLASH_LOG_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FLASH_PART_LOG_OFFSET   0x00000000U
#define FLASH_PART_LOG_SIZE     (16U * 1024U * 1024U)
#define FLASH_PART_MSC_OFFSET   0x01000000U
#define FLASH_PART_MSC_SIZE     (32U * 1024U * 1024U)
#define FLASH_PART_FREE_OFFSET  0x03000000U
#define FLASH_PART_FREE_SIZE    (16U * 1024U * 1024U)

#define FLASH_LOG_SECTOR_SIZE   4096U
#define FLASH_LOG_NUM_SECTORS   (FLASH_PART_LOG_SIZE / FLASH_LOG_SECTOR_SIZE) /* 4096 */
#define FLASH_LOG_MAGIC         0xA5U
#define FLASH_LOG_HDR_SIZE      4U
#define FLASH_LOG_CRC_SIZE      2U
#define FLASH_LOG_MAX_PAYLOAD   240U

#define FLASH_LOG_SCHEMA_SENSOR_1MIN 1U
#define FLASH_LOG_SCHEMA_TIME_ANCHOR 2U
#define FLASH_LOG_SCHEMA_DESC        250U /* Single-frame self-describing schema text */

/* `flags` bit definitions */
#define FLASH_LOG_FLAG_TIME_SRC_MASK 0x03U /* 0=UNSET, 1=MANUAL, 2=BLE_SYNCED */
#define FLASH_LOG_FLAG_ENV_VALID     0x04U
#define FLASH_LOG_FLAG_VBUS_PRESENT  0x08U

struct __attribute__((packed)) flash_log_hdr {
	uint8_t magic;       /* 0xA5 */
	uint8_t schema_ver;  /* 1, 2, 250, ... */
	uint8_t payload_len; /* 0..240 */
	uint8_t flags;       /* time_src[1:0] | env_valid[2] | vbus[3] */
};

/* Schema v1 payload (23 bytes -> 29 bytes total on flash) */
struct __attribute__((packed)) flash_log_sensor_v1 {
	uint16_t boot_id;
	uint32_t seq_id;
	uint32_t uptime_s;
	uint32_t unix_ts;     /* 0 if time_src == UNSET */
	int16_t  temp_c_x100; /* 0.01 C */
	uint16_t rh_pct_x100; /* 0.01 %RH */
	uint16_t steps_delta; /* Steps taken in this interval */
	uint8_t  activity;    /* enum imu_activity */
	uint8_t  soc_pct;     /* 0..100% */
	uint16_t vbat_mv;     /* Battery voltage in mV */
	uint8_t  duration_s;  /* Interval length in seconds (60 normal, 1..59 partial) */
};

/* Schema v2 payload (18 bytes -> 24 bytes total on flash) */
struct __attribute__((packed)) flash_log_anchor_v2 {
	uint16_t boot_id;
	uint32_t seq_id;
	uint32_t uptime_s;
	uint32_t unix_ts;      /* New Unix timestamp */
	uint32_t prev_unix_ts; /* Previous Unix timestamp (0 if UNSET) */
};

struct flash_log_info {
	bool     ready;
	uint16_t boot_id;
	uint32_t head_sector;
	uint16_t head_offset;
	uint32_t next_seq;
	uint16_t buffered_bytes;
};

int flash_log_init(void);

int flash_log_append_sensor_1min(float temp_c, float rh_pct, bool env_valid,
				 uint16_t steps_delta, uint8_t activity,
				 uint8_t soc_pct, uint16_t vbat_mv, bool vbus_present,
				 uint8_t duration_s);

int flash_log_append_time_anchor(uint32_t new_unix_ts, uint32_t prev_unix_ts, uint8_t time_src);

int flash_log_flush(void);

void flash_log_get_info(struct flash_log_info *out);

/* Reloads up to `max_samples` most recent valid Temp/RH points (oldest..newest) from flash */
size_t flash_log_load_recent_env(int16_t *temp_x10_out, uint8_t *rh_out, size_t max_samples);

#endif /* SMARTWATCH_MANAGERS_FLASH_LOG_H_ */
