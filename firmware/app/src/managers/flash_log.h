/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * LittleFS Rotating Plain-Text NDJSON Logger on 16 MB External NOR Flash
 * (`sensor_lfs_partition` on U6 Winbond W25Q512JVEIQ, mounted at `/lfs`)
 *
 * 64 MB W25Q512JV DTS Partition Map:
 *   - 0x00000000 .. 0x00FFFFFF (16 MB) : `sensor_lfs_partition` (LittleFS rotating .jsonl logs)
 *   - 0x01000000 .. 0x02FFFFFF (32 MB) : `usb_msc_partition`    (Reserved for USB flash drive)
 *   - 0x03000000 .. 0x03FFFFFF (16 MB) : `free_ext_partition`   (Reserved / free)
 *
 * Archival 10-Year Readability:
 *   - Every record is one self-describing UTF-8 JSON line (`\n`-terminated) in `/lfs/log_NNNNN.jsonl`
 *   - Rotates every 256 KB (~28 hours/file), retains newest 60 files (~15 MB / ~2.3 months)
 *   - 2 KB SRAM write-coalescing buffer (~13 min); flushed on full, POWER OFF, and REBOOT
 */

#ifndef SMARTWATCH_MANAGERS_FLASH_LOG_H_
#define SMARTWATCH_MANAGERS_FLASH_LOG_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct flash_log_info {
	bool     ready;
	uint16_t boot_id;
	uint16_t file_count;
	uint16_t max_files;
	uint32_t active_file_idx;
	uint32_t active_file_bytes;
	uint32_t total_log_bytes;
	uint32_t fs_used_kb;
	uint32_t fs_total_kb;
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
void flash_log_refresh_stats(void);

/* Reloads up to `max_samples` most recent valid Temp/RH/SoC points (oldest..newest) from `/lfs` */
size_t flash_log_load_recent_env(int16_t *temp_x10_out, uint8_t *rh_out,
				 uint8_t *soc_out, size_t max_samples);

/*
 * Computes the optimal `(file_idx, file_offset)` starting point for syncing records
 * with `seq >= min_seq`, jumping directly near the tail of the active log file
 * for incremental syncs instead of scanning from byte 0.
 */
void flash_log_find_sync_start(uint32_t min_seq, uint32_t *file_idx_out,
			       uint32_t *file_offset_out);

/*
 * Reads the next `\n`-terminated `.jsonl` record starting at `*file_offset_inout`
 * from `/lfs/log_<file_idx>.jsonl` (without trailing `\n`), advancing `*file_offset_inout`.
 * Uses a 2 KB block read cache so sequential line reads require 1 flash read per ~15 lines.
 * Returns line length (> 0) on success, 0 on EOF, or < 0 on error.
 */
int flash_log_read_next_line(uint32_t file_idx, uint32_t *file_offset_inout,
			     char *line_out, size_t line_cap, uint32_t *seq_out);

/* RTT developer helpers */
void flash_log_rtt_list_files(void);
void flash_log_rtt_tail(uint8_t max_lines);
void flash_log_rtt_dump_steps(void);

#endif /* SMARTWATCH_MANAGERS_FLASH_LOG_H_ */
