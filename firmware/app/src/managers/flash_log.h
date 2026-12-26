/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * LittleFS Self-Describing Binary HSSF v1 Logger (`/lfs/bNNNNN_SSS.hssf`)
 * on 16 MB External NOR Flash (`sensor_lfs_partition` on U6 Winbond W25Q512JVEIQ)
 *
 * 64 MB W25Q512JV DTS Partition Map:
 *   - 0x00000000 .. 0x00FFFFFF (16 MB) : `sensor_lfs_partition` (LittleFS .hssf telemetry)
 *   - 0x01000000 .. 0x02FFFFFF (32 MB) : `usb_msc_partition`    (Reserved for USB flash drive)
 *   - 0x03000000 .. 0x03FFFFFF (16 MB) : `free_ext_partition`   (Reserved / free)
 *
 * HSSF v1 Telemetry Layout:
 *   - One `.hssf` segment per boot (`/lfs/b%05u_%03u.hssf`), rotating at 256 KB (~4.5 days/file)
 *   - Retains up to 14 MB (~250 days of 1-minute decoupled SHT41 + BMI270 + nPM1300 records)
 *   - 2 KB SRAM coalescing buffer (~50 min) flushed with CRC-32 checkpoints (`rec_2`) and
 *     sealed on rotation / clean shutdown with an `"FSSH"` summary (`rec_3`)
 */

#ifndef SMARTWATCH_MANAGERS_FLASH_LOG_H_
#define SMARTWATCH_MANAGERS_FLASH_LOG_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HSSF_REC_SHT41         16U
#define HSSF_REC_BMI270_STEPS  17U
#define HSSF_REC_NPM1300_POWER 18U
#define HSSF_REC_SPORTS_EVENT  19U
#define HSSF_REC_SPORTS_HR     20U

struct flash_log_info {
	bool     ready;
	bool     mounting;
	uint16_t boot_id;
	uint16_t file_count;
	uint16_t max_files;
	uint16_t active_file_seq;
	uint32_t active_file_bytes;
	uint32_t total_log_bytes;
	uint32_t fs_used_kb;
	uint32_t fs_total_kb;
	uint32_t record_count;
	uint16_t buffered_bytes;
};

struct flash_log_seg_info {
	uint16_t boot_id;
	uint16_t file_seq;
	uint32_t size;
};

struct sports_history_entry;

int flash_log_init(void);
int flash_log_init_async(void (*on_ready_cb)(void));

int flash_log_append_sensor_1min(float temp_c, float rh_pct, bool env_valid,
				 uint16_t steps_delta, uint8_t activity,
				 uint8_t soc_pct, uint16_t vbat_mv, bool vbus_present,
				 uint8_t duration_s);

int flash_log_append_time_sync(int64_t unix_utc_ms, uint8_t time_src);

int flash_log_append_sports_event(uint32_t session_id, const char *event);

int flash_log_append_sports_hr(uint32_t session_id, uint8_t avg_bpm,
			       uint8_t min_bpm, uint8_t max_bpm, uint8_t samples);

int flash_log_flush(void);

/* Flushes buffered records and appends an FSSH summary checkpoint while keeping the segment open */
int flash_log_checkpoint_summary(const char *reason);

int flash_log_close_shutdown(const char *reason);

void flash_log_get_info(struct flash_log_info *out);
void flash_log_refresh_stats(void);

/* Reloads up to `max_samples` most recent valid Temp/RH/SoC points (oldest..newest) from `/lfs` */
size_t flash_log_load_recent_env(int16_t *temp_x10_out, uint8_t *rh_out,
				 uint8_t *soc_out, size_t max_samples);

/* Loads/saves compact recent sports workout cache (`/lfs/sports_hist.bin`, newest first) */
size_t flash_log_load_sports_history(struct sports_history_entry *out, size_t max_entries);
int flash_log_save_sports_history(const struct sports_history_entry *entries, size_t count);

/* Loads/saves cached 1-bpp dithered moon bitmap (`/lfs/moon.bin`) */
bool flash_log_load_moon_bitmap(uint8_t *bitmap_out, size_t bitmap_len, uint32_t *yyyymmdd_out);
int flash_log_save_moon_bitmap(const uint8_t *bitmap, size_t bitmap_len, uint32_t yyyymmdd);

/*
 * Flushes buffered HSSF records and computes the segment index & byte offset to stream
 * over BLE starting from `(from_boot_id, from_file_seq, from_offset)`.
 * Passing `(0, 0, 0)` plans a full sync of all segments from byte 0.
 */
size_t flash_log_plan_sync(uint16_t from_boot_id, uint16_t from_file_seq,
			   uint32_t from_offset, uint32_t *start_offset_out,
			   uint16_t *segs_to_send_out, uint32_t *total_bytes_out);

bool flash_log_get_segment_at(size_t seg_idx, struct flash_log_seg_info *out);

/*
 * Reads up to `max_len` raw HSSF bytes from `/lfs/b<boot_id>_<file_seq>.hssf` at `offset`
 * backed by a 2 KB sequential block read cache.
 * Returns bytes read (> 0), 0 on EOF, or < 0 on error.
 */
int flash_log_read_chunk(uint16_t boot_id, uint16_t file_seq,
			 uint32_t offset, uint8_t *out, size_t max_len);

/* RTT developer helpers */
void flash_log_rtt_list_files(void);
void flash_log_rtt_tail(uint8_t max_records);
void flash_log_rtt_dump_steps(void);

#endif /* SMARTWATCH_MANAGERS_FLASH_LOG_H_ */
