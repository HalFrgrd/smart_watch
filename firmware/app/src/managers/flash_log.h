/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * 16 MB External NOR Flash Circular Sensor Logger (U6 Winbond W25Q512JVEIQ)
 *
 * 64 MB W25Q512JV Partition Map:
 *   - 0x00000000 .. 0x00FFFFFF (16 MB) : Circular 32-byte sensor & time-anchor log (~1.0 yr)
 *   - 0x01000000 .. 0x02FFFFFF (32 MB) : Reserved for USB Mass Storage (MSC) flash drive
 *   - 0x03000000 .. 0x03FFFFFF (16 MB) : Reserved / free for future use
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
#define FLASH_LOG_REC_SIZE      32U
#define FLASH_LOG_RECS_PER_SECT (FLASH_LOG_SECTOR_SIZE / FLASH_LOG_REC_SIZE) /* 128 */
#define FLASH_LOG_NUM_SECTORS   (FLASH_PART_LOG_SIZE / FLASH_LOG_SECTOR_SIZE) /* 4096 */
#define FLASH_LOG_CAPACITY_RECS (FLASH_PART_LOG_SIZE / FLASH_LOG_REC_SIZE)    /* 524288 */

#define FLASH_LOG_SCHEMA_SENSOR_1MIN 1U
#define FLASH_LOG_SCHEMA_TIME_ANCHOR 2U
#define FLASH_LOG_SCHEMA_DESC        250U /* Self-describing schema definition chunks */
#define FLASH_LOG_DESC_LAST_CHUNK    0x80U

/* `flags` bit definitions */
#define FLASH_LOG_FLAG_TIME_SRC_MASK 0x03U /* 0=UNSET, 1=MANUAL, 2=BLE_SYNCED */
#define FLASH_LOG_FLAG_ENV_VALID     0x04U
#define FLASH_LOG_FLAG_VBUS_PRESENT  0x08U

struct __attribute__((packed)) flash_log_rec {
	uint8_t  schema_ver; /* 1 = SENSOR_1MIN, 2 = TIME_ANCHOR */
	uint8_t  flags;      /* time_src[1:0] | env_valid[2] | vbus[3] */
	uint16_t boot_id;    /* Power-cycle iteration (persisted in internal ZMS) */
	uint32_t seq_id;     /* Monotonic global record ID */
	uint32_t uptime_s;   /* Seconds since boot */
	uint32_t unix_ts;    /* True Unix timestamp (0 if time_src == UNSET) */
	union {
		struct __attribute__((packed)) {
			int16_t  temp_c_x100; /* SHT41 temp in 0.01 C */
			uint16_t rh_pct_x100; /* SHT41 RH in 0.01 %RH */
			uint16_t steps_delta; /* Steps taken during this interval */
			uint8_t  activity;    /* enum imu_activity */
			uint8_t  soc_pct;     /* Battery SoC 0..100% */
			uint16_t vbat_mv;     /* Battery voltage in mV */
			uint8_t  duration_s;  /* Interval length in seconds (60 normal, 1..59 partial) */
			uint8_t  reserved[3];
		} sensor;
		struct __attribute__((packed)) {
			uint32_t prev_unix_ts; /* Previous clock value (0 if previously UNSET) */
			uint8_t  reserved[10];
		} anchor;
		struct __attribute__((packed)) {
			uint8_t target_schema; /* Schema ID being described (e.g. 1, 2) */
			uint8_t chunk_idx;     /* 0..127; bit 7 (0x80) = final chunk */
			char    text[12];      /* ASCII "<struct_fmt>:<field1,field2,...>" */
		} desc;
		uint8_t raw[14];
	} payload;
	uint16_t crc16;      /* CRC-16/CCITT-FALSE over bytes 0..29 */
};

struct flash_log_info {
	bool     ready;
	uint16_t boot_id;
	uint32_t tail_seq;       /* Oldest available seq_id (inclusive) */
	uint32_t head_seq;       /* Next seq_id to be written (exclusive; count = head - tail) */
	uint16_t buffered_count; /* Unflushed records currently in SRAM buffer */
};

int flash_log_init(void);

int flash_log_append_sensor_1min(float temp_c, float rh_pct, bool env_valid,
				 uint16_t steps_delta, uint8_t activity,
				 uint8_t soc_pct, uint16_t vbat_mv, bool vbus_present,
				 uint8_t duration_s);

int flash_log_append_time_anchor(uint32_t new_unix_ts, uint32_t prev_unix_ts, uint8_t time_src);

int flash_log_flush(void);

void flash_log_get_info(struct flash_log_info *out);
int flash_log_read_by_seq(uint32_t seq_id, struct flash_log_rec *out);

/* Reloads up to `max_samples` most recent valid Temp/RH points (oldest..newest) from flash */
size_t flash_log_load_recent_env(int16_t *temp_x10_out, uint8_t *rh_out, size_t max_samples);

#endif /* SMARTWATCH_MANAGERS_FLASH_LOG_H_ */
