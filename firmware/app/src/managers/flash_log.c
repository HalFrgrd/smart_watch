/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * LittleFS Rotating Plain-Text NDJSON Logger (`/lfs/log_NNNNN.jsonl`)
 * on 16 MB External NOR Flash (`sensor_lfs_partition` on U6 W25Q512JVEIQ)
 */

#include "managers/flash_log.h"
#include "build_info.h"
#include "hal/imu_mag_ll.h"
#include "managers/time_mgr.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/fs/fs.h>
#include <zephyr/fs/littlefs.h>
#include <zephyr/settings/settings.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#define BOOT_ID_SETTINGS_KEY "sw/boot_id"
#define LFS_MOUNT_POINT      "/lfs"
#define LOG_FILE_MAX_BYTES   (256U * 1024U) /* ~28 hours of 1-min NDJSON per file */
#define LOG_MAX_FILES        60U            /* 60 x 256 KB = 15 MB (1 MB LittleFS headroom) */
#define RAM_BUF_BYTES        2048U          /* ~13 min coalescing buffer */

FS_LITTLEFS_DECLARE_DEFAULT_CONFIG(sensor_lfs_cfg);
static struct fs_mount_t sensor_lfs_mnt = {
	.type = FS_LITTLEFS,
	.fs_data = &sensor_lfs_cfg,
	.storage_dev = (void *)PARTITION_ID(sensor_lfs_partition),
	.mnt_point = LFS_MOUNT_POINT,
};

static K_MUTEX_DEFINE(flog_mutex);
static bool flog_ready;
static uint16_t cur_boot_id = 1U;
static uint16_t cached_file_count;
static uint32_t active_file_idx;
static uint32_t active_file_bytes;
static uint32_t cached_total_log_bytes;
static uint32_t cached_fs_used_kb;
static uint32_t cached_fs_total_kb;
static uint32_t next_seq;

/* 2 KB SRAM line buffer */
static char ram_buf[RAM_BUF_BYTES];
static uint16_t ram_used;

/* Shared static directory entry & I/O scratch buffers (protected by `flog_mutex`) */
static struct fs_dirent dir_entry_buf;
static char io_scratch[1537];
static char line_scratch[256];

/* 2 KB block read cache for fast sequential BLE log sync without per-line open/seek/close */
#define READ_CACHE_BYTES 2048U
static char read_cache_buf[READ_CACHE_BYTES];
static uint32_t read_cache_file_idx = UINT32_MAX;
static uint32_t read_cache_base_off;
static uint16_t read_cache_len;
static bool read_cache_eof;

static void invalidate_read_cache_locked(void)
{
	read_cache_file_idx = UINT32_MAX;
	read_cache_base_off = 0U;
	read_cache_len = 0U;
	read_cache_eof = false;
}

static const char *time_src_str(uint8_t src)
{
	switch (src & 0x03U) {
	case WATCH_TIME_SRC_BLE:    return "BLE";
	case WATCH_TIME_SRC_MANUAL: return "MANUAL";
	case WATCH_TIME_SRC_RTC:    return "RTC";
	case WATCH_TIME_SRC_UNSET:
	default:                    return "UNSET";
	}
}

static const char *activity_name(uint8_t act)
{
	switch ((enum imu_activity)act) {
	case IMU_ACT_STILL:   return "STILL";
	case IMU_ACT_WALK:    return "WALK";
	case IMU_ACT_RUN:     return "RUN";
	case IMU_ACT_UNKNOWN:
	default:              return "UNK";
	}
}

static void format_log_path(uint32_t idx, char *out, size_t cap)
{
	snprintf(out, cap, "%s/log_%05u.jsonl", LFS_MOUNT_POINT, (unsigned int)(idx % 100000U));
}

static bool parse_log_filename(const char *name, uint32_t *idx_out)
{
	if (strncmp(name, "log_", 4) != 0) {
		return false;
	}
	char *endp = NULL;
	unsigned long v = strtoul(name + 4, &endp, 10);

	if (endp == (name + 4) || strcmp(endp, ".jsonl") != 0) {
		return false;
	}
	*idx_out = (uint32_t)v;
	return true;
}

static uint32_t recover_next_seq_from_file_locked(const char *path, uint32_t file_size)
{
	struct fs_file_t f;

	fs_file_t_init(&f);
	if (fs_open(&f, path, FS_O_READ) < 0) {
		return 0U;
	}

	off_t start = (file_size > 1024U) ? (off_t)(file_size - 1024U) : 0;

	(void)fs_seek(&f, start, FS_SEEK_SET);
	ssize_t n = fs_read(&f, io_scratch, 1024U);

	(void)fs_close(&f);
	if (n <= 0) {
		return 0U;
	}
	io_scratch[n] = '\0';

	/* Scan for highest `"seq":<N>` in tail chunk */
	uint32_t max_seq = 0U;
	bool found = false;
	const char *p = io_scratch;

	while ((p = strstr(p, "\"seq\":")) != NULL) {
		p += 6;
		unsigned long v = strtoul(p, NULL, 10);

		if (!found || (uint32_t)v >= max_seq) {
			max_seq = (uint32_t)v;
			found = true;
		}
	}
	return found ? (max_seq + 1U) : 0U;
}

static void refresh_fs_statvfs_locked(void)
{
	struct fs_statvfs sbuf;

	if (fs_statvfs(LFS_MOUNT_POINT, &sbuf) == 0) {
		uint64_t bsz = (uint64_t)sbuf.f_frsize;
		uint64_t tot = (uint64_t)sbuf.f_blocks * bsz;
		uint64_t used = (sbuf.f_blocks >= sbuf.f_bfree)
					? ((uint64_t)(sbuf.f_blocks - sbuf.f_bfree) * bsz)
					: 0ULL;

		cached_fs_total_kb = (uint32_t)(tot / 1024ULL);
		cached_fs_used_kb  = (uint32_t)(used / 1024ULL);
	}
}

static void scan_dir_stats_locked(bool recover_seq)
{
	struct fs_dir_t dir;

	fs_dir_t_init(&dir);
	cached_file_count = 0U;
	cached_total_log_bytes = 0U;
	if (recover_seq) {
		active_file_idx = 0U;
		active_file_bytes = 0U;
		next_seq = 0U;
	}

	if (fs_opendir(&dir, LFS_MOUNT_POINT) != 0) {
		return;
	}

	bool found_any = false;
	uint32_t max_idx = 0U;
	uint32_t max_sz = 0U;

	while (fs_readdir(&dir, &dir_entry_buf) == 0 && dir_entry_buf.name[0] != '\0') {
		uint32_t idx = 0U;

		if (dir_entry_buf.type == FS_DIR_ENTRY_FILE &&
		    parse_log_filename(dir_entry_buf.name, &idx)) {
			cached_file_count++;
			cached_total_log_bytes += (uint32_t)dir_entry_buf.size;
			if (!found_any || idx >= max_idx) {
				found_any = true;
				max_idx = idx;
				max_sz = (uint32_t)dir_entry_buf.size;
			}
		}
	}
	(void)fs_closedir(&dir);

	if (recover_seq && found_any) {
		active_file_idx = max_idx;
		active_file_bytes = max_sz;
		char path[40];

		format_log_path(active_file_idx, path, sizeof(path));
		next_seq = recover_next_seq_from_file_locked(path, active_file_bytes);
	}
}

static void discover_active_file_locked(void)
{
	scan_dir_stats_locked(true);
	refresh_fs_statvfs_locked();
}

static int flush_ram_buffer_locked(bool refresh_statvfs)
{
	if (!flog_ready || ram_used == 0U) {
		return 0;
	}

	bool rotated_or_new = (active_file_bytes == 0U);

	/* Rotate to next file if active file would exceed 256 KB */
	if (active_file_bytes > 0U && (active_file_bytes + ram_used) > LOG_FILE_MAX_BYTES) {
		active_file_idx++;
		active_file_bytes = 0U;
		rotated_or_new = true;

		/* Enforce circular 15 MB cap by pruning files older than LOG_MAX_FILES */
		if (active_file_idx >= LOG_MAX_FILES) {
			char old_path[40];

			format_log_path(active_file_idx - LOG_MAX_FILES, old_path, sizeof(old_path));
			(void)fs_unlink(old_path);
		}
	}

	char path[40];

	format_log_path(active_file_idx, path, sizeof(path));

	struct fs_file_t f;

	fs_file_t_init(&f);
	int rc = fs_open(&f, path, FS_O_CREATE | FS_O_WRITE | FS_O_APPEND);

	if (rc < 0) {
		printk("[FLOG][ERR] open %s failed (%d)\n", path, rc);
		return rc;
	}

	ssize_t wr = fs_write(&f, ram_buf, ram_used);
	int cl = fs_close(&f);

	if (wr < 0 || (uint16_t)wr != ram_used || cl < 0) {
		printk("[FLOG][ERR] write %s failed (wr=%d cl=%d)\n", path, (int)wr, cl);
		return (wr < 0) ? (int)wr : cl;
	}

	active_file_bytes += ram_used;
	cached_total_log_bytes += ram_used;
	ram_used = 0U;
	invalidate_read_cache_locked();

	if (rotated_or_new) {
		scan_dir_stats_locked(false);
	}
	if (refresh_statvfs) {
		refresh_fs_statvfs_locked();
	}
	return 0;
}

static int append_line_locked(const char *line, size_t len, bool *did_flush_out)
{
	if (did_flush_out != NULL) {
		*did_flush_out = false;
	}
	if (len == 0U || len >= RAM_BUF_BYTES) {
		return -EINVAL;
	}
	if ((size_t)ram_used + len > RAM_BUF_BYTES) {
		int rc = flush_ram_buffer_locked(true);

		if (rc != 0) {
			return rc;
		}
		if (did_flush_out != NULL) {
			*did_flush_out = true;
		}
	}
	memcpy(&ram_buf[ram_used], line, len);
	ram_used = (uint16_t)(ram_used + len);
	return 0;
}

int flash_log_init(void)
{
	if (IS_ENABLED(CONFIG_SETTINGS)) {
		uint16_t prev_id = 0U;

		if (settings_load_one(BOOT_ID_SETTINGS_KEY, &prev_id, sizeof(prev_id)) ==
		    (ssize_t)sizeof(prev_id)) {
			cur_boot_id = (uint16_t)(prev_id + 1U);
			if (cur_boot_id == 0U) {
				cur_boot_id = 1U;
			}
		} else {
			cur_boot_id = 1U;
		}
		(void)settings_save_one(BOOT_ID_SETTINGS_KEY, &cur_boot_id, sizeof(cur_boot_id));
	}

	int rc = fs_mount(&sensor_lfs_mnt);

	if (rc < 0) {
		printk("[FLOG][ERR] LittleFS mount %s failed (%d)\n", LFS_MOUNT_POINT, rc);
		return rc;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	discover_active_file_locked();
	flog_ready = true;

	/* Log self-describing boot metadata JSON line (unix_s is strictly UTC; tz_min = local offset) */
	char line[256];
	int n = snprintf(line, sizeof(line),
			 "{\"type\":\"meta\",\"hw\":\"HalFgrd,rev13smartwatch,nrf54l15,"
			 "bmi270imu,sht41env,bmm150mag,npm1300pmic,w25q512jv\","
			 "\"fw\":\"%s\",\"built\":\"%s\",\"boot\":%u,\"tz_min\":%d,\"seq\":%u}\n",
			 build_info_git_hash(), build_info_build_time(),
			 (unsigned int)cur_boot_id, (int)time_mgr_get_tz_offset_min(), next_seq);

	if (n > 0 && (size_t)n < sizeof(line)) {
		next_seq++;
		(void)append_line_locked(line, (size_t)n, NULL);
	}

	uint32_t f_idx = active_file_idx;
	uint32_t f_sz = active_file_bytes;
	uint32_t n_seq = next_seq;
	uint16_t f_cnt = cached_file_count;
	uint32_t u_kb = cached_fs_used_kb;
	uint32_t t_kb = cached_fs_total_kb;

	(void)k_mutex_unlock(&flog_mutex);

	printk("[FLOG] LittleFS %s ready | fw[%s %s] boot=%u | files=%u (%u/%u KB) | log_%05u.jsonl (%u B) | seq=%u\n",
	       LFS_MOUNT_POINT, build_info_git_hash(), build_info_build_time(),
	       (unsigned int)cur_boot_id, (unsigned int)f_cnt, u_kb, t_kb,
	       (unsigned int)f_idx, f_sz, n_seq);
	return 0;
}

int flash_log_append_sensor_1min(float temp_c, float rh_pct, bool env_valid,
				 uint16_t steps_delta, uint8_t activity,
				 uint8_t soc_pct, uint16_t vbat_mv, bool vbus_present,
				 uint8_t duration_s)
{
	if (!flog_ready) {
		return -ENODEV;
	}

	enum watch_time_source tsrc = time_mgr_get_source();
	uint32_t unix_ts = time_mgr_get_unix_sec();
	uint32_t uptime_s = (uint32_t)(k_uptime_get() / 1000LL);

	int32_t t100 = CLAMP((int32_t)lroundf(temp_c * 100.0f), -4000, 12500);
	int32_t h100 = CLAMP((int32_t)lroundf(rh_pct * 100.0f), 0, 10000);
	int32_t t_abs = (t100 < 0) ? -t100 : t100;

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);

	char line[256];
	int n;

	if (env_valid) {
		n = snprintf(line, sizeof(line),
			     "{\"type\":\"sensor\",\"boot\":%u,\"seq\":%u,\"uptime_s\":%u,"
			     "\"unix_s\":%u,\"time_src\":\"%s\","
			     "\"temp_c\":%s%d.%02d,\"rh_pct\":%d.%02d,"
			     "\"steps\":%u,\"act\":\"%s\",\"soc_pct\":%u,"
			     "\"vbat_mv\":%u,\"dur_s\":%u%s}\n",
			     (unsigned int)cur_boot_id, next_seq, uptime_s,
			     unix_ts, time_src_str((uint8_t)tsrc),
			     (t100 < 0) ? "-" : "", (int)(t_abs / 100), (int)(t_abs % 100),
			     (int)(h100 / 100), (int)(h100 % 100),
			     (unsigned int)steps_delta, activity_name(activity),
			     (unsigned int)((soc_pct > 100U) ? 100U : soc_pct),
			     (unsigned int)vbat_mv, (unsigned int)duration_s,
			     vbus_present ? ",\"usb\":true" : "");
	} else {
		n = snprintf(line, sizeof(line),
			     "{\"type\":\"sensor\",\"boot\":%u,\"seq\":%u,\"uptime_s\":%u,"
			     "\"unix_s\":%u,\"time_src\":\"%s\","
			     "\"steps\":%u,\"act\":\"%s\",\"soc_pct\":%u,"
			     "\"vbat_mv\":%u,\"dur_s\":%u%s}\n",
			     (unsigned int)cur_boot_id, next_seq, uptime_s,
			     unix_ts, time_src_str((uint8_t)tsrc),
			     (unsigned int)steps_delta, activity_name(activity),
			     (unsigned int)((soc_pct > 100U) ? 100U : soc_pct),
			     (unsigned int)vbat_mv, (unsigned int)duration_s,
			     vbus_present ? ",\"usb\":true" : "");
	}

	int rc = -ENOMEM;
	bool did_flush = false;

	if (n > 0 && (size_t)n < sizeof(line)) {
		next_seq++;
		rc = append_line_locked(line, (size_t)n, &did_flush);
	}

	(void)k_mutex_unlock(&flog_mutex);

	/* Piggyback ZMS wall-clock checkpoint on every ~13 min LittleFS flush (outside mutex) */
	if (did_flush) {
		time_mgr_save_now();
	}
	return rc;
}

int flash_log_append_time_anchor(uint32_t new_unix_ts, uint32_t prev_unix_ts, uint8_t time_src)
{
	if (!flog_ready) {
		return -ENODEV;
	}

	uint32_t uptime_s = (uint32_t)(k_uptime_get() / 1000LL);

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);

	char line[224];
	int n = snprintf(line, sizeof(line),
			 "{\"type\":\"time_anchor\",\"boot\":%u,\"seq\":%u,\"uptime_s\":%u,"
			 "\"unix_s\":%u,\"prev_unix_s\":%u,\"tz_min\":%d,\"time_src\":\"%s\"}\n",
			 (unsigned int)cur_boot_id, next_seq, uptime_s,
			 new_unix_ts, prev_unix_ts, (int)time_mgr_get_tz_offset_min(),
			 time_src_str(time_src));
	int rc = -ENOMEM;

	if (n > 0 && (size_t)n < sizeof(line)) {
		next_seq++;
		rc = append_line_locked(line, (size_t)n, NULL);
	}

	(void)k_mutex_unlock(&flog_mutex);
	return rc;
}

int flash_log_flush(void)
{
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	/* Fast pre-flash/shutdown flush: skip full 16 MB fs_statvfs() block scan */
	int rc = flush_ram_buffer_locked(false);

	(void)k_mutex_unlock(&flog_mutex);
	return rc;
}

void flash_log_get_info(struct flash_log_info *out)
{
	if (out == NULL) {
		return;
	}
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	out->ready = flog_ready;
	out->boot_id = cur_boot_id;
	out->file_count = cached_file_count;
	out->max_files = LOG_MAX_FILES;
	out->active_file_idx = active_file_idx;
	out->active_file_bytes = active_file_bytes;
	out->total_log_bytes = cached_total_log_bytes;
	out->fs_used_kb = cached_fs_used_kb;
	out->fs_total_kb = cached_fs_total_kb;
	out->next_seq = next_seq;
	out->buffered_bytes = ram_used;
	(void)k_mutex_unlock(&flog_mutex);
}

void flash_log_refresh_stats(void)
{
	if (!flog_ready) {
		return;
	}
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	scan_dir_stats_locked(false);
	refresh_fs_statvfs_locked();
	(void)k_mutex_unlock(&flog_mutex);
}

static void parse_jsonl_file_env(const char *path, uint32_t tail_max_bytes,
				 int16_t *temp_x10_ring, uint8_t *rh_ring,
				 uint8_t *soc_ring,
				 size_t cap, size_t *head, size_t *count)
{
	struct fs_file_t f;

	fs_file_t_init(&f);
	if (fs_open(&f, path, FS_O_READ) < 0) {
		return;
	}

	bool skip_first_partial = false;

	if (tail_max_bytes > 0U && fs_seek(&f, 0, FS_SEEK_END) == 0) {
		off_t fsz = fs_tell(&f);

		if (fsz > (off_t)tail_max_bytes) {
			(void)fs_seek(&f, fsz - (off_t)tail_max_bytes, FS_SEEK_SET);
			skip_first_partial = true;
		} else {
			(void)fs_seek(&f, 0, FS_SEEK_SET);
		}
	}

	size_t line_len = 0U;

	for (;;) {
		ssize_t n = fs_read(&f, io_scratch, sizeof(io_scratch) - 1U);

		if (n <= 0) {
			break;
		}
		for (ssize_t i = 0; i < n; i++) {
			char c = io_scratch[i];

			if (c == '\n') {
				if (skip_first_partial) {
					skip_first_partial = false;
					line_len = 0U;
					continue;
				}
				line_scratch[line_len] = '\0';
				const char *pt = strstr(line_scratch, "\"temp_c\":");
				const char *ph = strstr(line_scratch, "\"rh_pct\":");
				const char *ps = strstr(line_scratch, "\"soc_pct\":");

				if (pt != NULL && ph != NULL) {
					float tc = strtof(pt + 9, NULL);
					float rh = strtof(ph + 9, NULL);

					temp_x10_ring[*head] = (int16_t)CLAMP(
						(int32_t)lroundf(tc * 10.0f), -400, 1250);
					rh_ring[*head] = (uint8_t)CLAMP(
						(int32_t)lroundf(rh), 0, 100);
					if (soc_ring != NULL) {
						if (ps != NULL) {
							long sc = strtol(ps + 10, NULL, 10);

							soc_ring[*head] = (uint8_t)CLAMP(sc, 0L, 100L);
						} else {
							soc_ring[*head] = 0xFFU;
						}
					}
					*head = (*head + 1U) % cap;
					if (*count < cap) {
						(*count)++;
					}
				}
				line_len = 0U;
			} else if (line_len < (sizeof(line_scratch) - 1U)) {
				line_scratch[line_len++] = c;
			}
		}
	}

	(void)fs_close(&f);
}

static void reverse_env_slice(int16_t *temp_x10_out, uint8_t *rh_out,
			      uint8_t *soc_out, size_t a, size_t b)
{
	while (a < b) {
		int16_t tt = temp_x10_out[a];
		uint8_t tr = rh_out[a];

		temp_x10_out[a] = temp_x10_out[b];
		temp_x10_out[b] = tt;
		rh_out[a] = rh_out[b];
		rh_out[b] = tr;
		if (soc_out != NULL) {
			uint8_t ts = soc_out[a];

			soc_out[a] = soc_out[b];
			soc_out[b] = ts;
		}
		a++;
		b--;
	}
}

size_t flash_log_load_recent_env(int16_t *temp_x10_out, uint8_t *rh_out,
				 uint8_t *soc_out, size_t max_samples)
{
	if (!flog_ready || temp_x10_out == NULL || rh_out == NULL || max_samples == 0U) {
		return 0U;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);

	size_t ring_head = 0U;
	size_t ring_cnt = 0U;
	char path[40];
	uint32_t max_window_bytes = (uint32_t)max_samples * 220U;

	/* Read previous file tail (if needed) then active file so chronological order is preserved */
	if (active_file_idx > 0U && active_file_bytes < max_window_bytes) {
		uint32_t prev_tail = max_window_bytes - active_file_bytes;

		format_log_path(active_file_idx - 1U, path, sizeof(path));
		parse_jsonl_file_env(path, prev_tail, temp_x10_out, rh_out, soc_out, max_samples,
				     &ring_head, &ring_cnt);
	}
	format_log_path(active_file_idx, path, sizeof(path));
	parse_jsonl_file_env(path, max_window_bytes, temp_x10_out, rh_out, soc_out, max_samples,
			     &ring_head, &ring_cnt);

	(void)k_mutex_unlock(&flog_mutex);

	/* If ring wrapped, rotate left in-place so oldest is at index 0 */
	if (ring_cnt == max_samples && ring_head != 0U) {
		reverse_env_slice(temp_x10_out, rh_out, soc_out, 0U, ring_head - 1U);
		reverse_env_slice(temp_x10_out, rh_out, soc_out, ring_head, max_samples - 1U);
		reverse_env_slice(temp_x10_out, rh_out, soc_out, 0U, max_samples - 1U);
	}

	return ring_cnt;
}

static int refill_read_cache_locked(uint32_t file_idx, uint32_t offset)
{
	char path[40];

	format_log_path(file_idx, path, sizeof(path));
	struct fs_file_t f;

	fs_file_t_init(&f);
	if (fs_open(&f, path, FS_O_READ) != 0) {
		invalidate_read_cache_locked();
		return -ENOENT;
	}

	if (fs_seek(&f, (off_t)offset, FS_SEEK_SET) != 0) {
		(void)fs_close(&f);
		invalidate_read_cache_locked();
		return 0;
	}

	ssize_t n = fs_read(&f, read_cache_buf, READ_CACHE_BYTES);

	(void)fs_close(&f);

	if (n <= 0) {
		read_cache_file_idx = file_idx;
		read_cache_base_off = offset;
		read_cache_len = 0U;
		read_cache_eof = true;
		return 0;
	}

	read_cache_file_idx = file_idx;
	read_cache_base_off = offset;
	read_cache_len = (uint16_t)n;
	read_cache_eof = ((size_t)n < READ_CACHE_BYTES);
	return (int)n;
}

void flash_log_find_sync_start(uint32_t min_seq, uint32_t *file_idx_out,
			       uint32_t *file_offset_out)
{
	if (file_idx_out == NULL || file_offset_out == NULL) {
		return;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	if (!flog_ready) {
		*file_idx_out = 0U;
		*file_offset_out = 0U;
		(void)k_mutex_unlock(&flog_mutex);
		return;
	}

	/* 1. Full resync (min_seq == 0): start at beginning of previous or active file */
	if (min_seq == 0U) {
		*file_idx_out = (active_file_idx > 0U) ? (active_file_idx - 1U) : active_file_idx;
		*file_offset_out = 0U;
		(void)k_mutex_unlock(&flog_mutex);
		return;
	}

	/* 2. Already up-to-date (min_seq >= next_seq): jump straight to EOF (0 flash reads) */
	if (min_seq >= next_seq) {
		*file_idx_out = active_file_idx;
		*file_offset_out = active_file_bytes;
		(void)k_mutex_unlock(&flog_mutex);
		return;
	}

	/*
	 * 3. Incremental sync for active records: jump near the tail of the active file.
	 *    Each JSONL record is ~130..185 bytes; allow 220 bytes/record + 16 records margin.
	 */
	uint32_t needed = next_seq - min_seq;
	uint64_t lookback64 = (uint64_t)(needed + 16U) * 220ULL;
	uint32_t lookback = (lookback64 > (uint64_t)UINT32_MAX)
				    ? UINT32_MAX
				    : (uint32_t)lookback64;

	if ((uint64_t)active_file_bytes > lookback64) {
		uint32_t guess_off = active_file_bytes - lookback;

		if (refill_read_cache_locked(active_file_idx, guess_off) > 0) {
			/* Advance past the partial line at guess_off to the first '\n' */
			uint16_t nl_pos = 0U;
			bool found_nl = false;

			while (nl_pos < read_cache_len) {
				if (read_cache_buf[nl_pos++] == '\n') {
					found_nl = true;
					break;
				}
			}
			if (found_nl && nl_pos < read_cache_len) {
				const char *line_start = &read_cache_buf[nl_pos];
				size_t rem = (size_t)(read_cache_len - nl_pos);
				const char *nl2 = memchr(line_start, '\n', rem);

				if (nl2 != NULL) {
					/* Parse "seq": from this complete line */
					size_t l_len = (size_t)(nl2 - line_start);
					char tmp[256];

					if (l_len >= sizeof(tmp)) {
						l_len = sizeof(tmp) - 1U;
					}
					memcpy(tmp, line_start, l_len);
					tmp[l_len] = '\0';
					const char *ps = strstr(tmp, "\"seq\":");

					if (ps != NULL) {
						char *endp = NULL;
						uint32_t found_seq =
							(uint32_t)strtoul(ps + 6, &endp, 10);
						if (endp != (ps + 6) && found_seq <= min_seq) {
							*file_idx_out = active_file_idx;
							*file_offset_out = guess_off + nl_pos;
							(void)k_mutex_unlock(&flog_mutex);
							return;
						}
					}
				}
			}
		}
	}

	/* Fallback: start from beginning of active file (or previous file if spans rotation) */
	*file_idx_out = (active_file_idx > 0U && active_file_bytes < lookback)
				? (active_file_idx - 1U)
				: active_file_idx;
	*file_offset_out = 0U;
	(void)k_mutex_unlock(&flog_mutex);
}

int flash_log_read_next_line(uint32_t file_idx, uint32_t *file_offset_inout,
			     char *line_out, size_t line_cap, uint32_t *seq_out)
{
	if (!flog_ready || file_offset_inout == NULL || line_out == NULL || line_cap < 2U) {
		return -EINVAL;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);

	uint32_t cur_off = *file_offset_inout;
	bool need_refill = true;

	if (file_idx == read_cache_file_idx &&
	    cur_off >= read_cache_base_off &&
	    cur_off < (read_cache_base_off + read_cache_len)) {
		uint32_t rel = cur_off - read_cache_base_off;
		uint32_t avail = read_cache_len - rel;

		if (memchr(&read_cache_buf[rel], '\n', avail) != NULL || read_cache_eof) {
			need_refill = false;
		}
	}

	if (need_refill) {
		int rc = refill_read_cache_locked(file_idx, cur_off);

		if (rc <= 0) {
			(void)k_mutex_unlock(&flog_mutex);
			return rc;
		}
	}

	uint32_t rel = cur_off - read_cache_base_off;
	uint32_t avail = read_cache_len - rel;
	const char *src = &read_cache_buf[rel];

	size_t len = 0U;
	bool found_nl = false;

	for (uint32_t i = 0U; i < avail; i++) {
		char c = src[i];

		cur_off++;
		if (c == '\n') {
			found_nl = true;
			break;
		}
		if (c != '\r' && len < (line_cap - 1U)) {
			line_out[len++] = c;
		}
	}
	line_out[len] = '\0';
	*file_offset_inout = cur_off;

	(void)k_mutex_unlock(&flog_mutex);

	if (len == 0U && !found_nl) {
		return 0;
	}

	if (seq_out != NULL) {
		const char *ps = strstr(line_out, "\"seq\":");

		*seq_out = (ps != NULL) ? (uint32_t)strtoul(ps + 6, NULL, 10) : 0U;
	}
	return (int)len;
}

void flash_log_rtt_list_files(void)
{
	if (!flog_ready) {
		printk("[FLOG] LittleFS not mounted.\n");
		return;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	struct fs_dir_t dir;

	fs_dir_t_init(&dir);
	if (fs_opendir(&dir, LFS_MOUNT_POINT) == 0) {
		uint32_t shown = 0U;

		printk("\n--- %s files (ram_buf=%u B) ---\n", LFS_MOUNT_POINT,
		       (unsigned int)ram_used);
		while (fs_readdir(&dir, &dir_entry_buf) == 0 && dir_entry_buf.name[0] != '\0') {
			printk("  %-20s %u B\n", dir_entry_buf.name,
			       (unsigned int)dir_entry_buf.size);
			shown++;
		}
		if (shown == 0U) {
			printk("  (no files yet)\n");
		}
		(void)fs_closedir(&dir);
	} else {
		printk("[FLOG] Failed to open %s\n", LFS_MOUNT_POINT);
	}
	(void)k_mutex_unlock(&flog_mutex);
}

void flash_log_rtt_tail(uint8_t max_lines)
{
	if (!flog_ready) {
		printk("[FLOG] LittleFS not mounted.\n");
		return;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	(void)flush_ram_buffer_locked(false);

	char path[40];

	format_log_path(active_file_idx, path, sizeof(path));
	struct fs_file_t f;

	fs_file_t_init(&f);
	if (fs_open(&f, path, FS_O_READ) == 0) {
		off_t start = (active_file_bytes > 1536U) ? (off_t)(active_file_bytes - 1536U) : 0;

		(void)fs_seek(&f, start, FS_SEEK_SET);
		ssize_t n = fs_read(&f, io_scratch, 1536U);

		(void)fs_close(&f);
		if (n > 0) {
			io_scratch[n] = '\0';
			const char *p = io_scratch;
			int nl_cnt = 0;

			for (ssize_t i = n - 1; i >= 0; i--) {
				if (io_scratch[i] == '\n') {
					nl_cnt++;
					if (nl_cnt > (int)max_lines) {
						p = &io_scratch[i + 1];
						break;
					}
				}
			}
			printk("\n--- tail %s ---\n%s\n", path, p);
		} else {
			printk("[FLOG] %s is empty.\n", path);
		}
	} else {
		printk("[FLOG] No log file (%s) yet.\n", path);
	}
	(void)k_mutex_unlock(&flog_mutex);
}

void flash_log_rtt_dump_steps(void)
{
	if (!flog_ready) {
		printk("[FLOG] LittleFS not mounted.\n");
		return;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	(void)flush_ram_buffer_locked(false);

	char path[40];

	format_log_path(active_file_idx, path, sizeof(path));
	struct fs_file_t f;

	fs_file_t_init(&f);
	if (fs_open(&f, path, FS_O_READ) != 0) {
		printk("[FLOG] Could not open %s\n", path);
		(void)k_mutex_unlock(&flog_mutex);
		return;
	}

	printk("\n--- %s: boot / time_anchor / steps!=0 / boot-tail summary ---\n", path);

	static char prev_sensor_line[256];
	prev_sensor_line[0] = '\0';
	size_t line_len = 0U;
	uint32_t printed = 0U;

	for (;;) {
		ssize_t n = fs_read(&f, io_scratch, sizeof(io_scratch) - 1U);

		if (n <= 0) {
			break;
		}
		for (ssize_t i = 0; i < n; i++) {
			char c = io_scratch[i];

			if (c == '\n') {
				line_scratch[line_len] = '\0';
				bool is_boot = (strstr(line_scratch, "\"type\":\"meta\"") != NULL) ||
					       (strstr(line_scratch, "\"type\":\"boot\"") != NULL);
				bool is_anchor = (strstr(line_scratch, "\"type\":\"time_anchor\"") != NULL);
				bool has_nonzero_steps = (strstr(line_scratch, "\"type\":\"sensor\"") != NULL) &&
							 (strstr(line_scratch, "\"steps\":0,") == NULL);

				if (is_boot && prev_sensor_line[0] != '\0') {
					printk("  [LAST-BEFORE-BOOT] %s\n", prev_sensor_line);
					prev_sensor_line[0] = '\0';
					if ((++printed % 6U) == 0U) {
						k_msleep(8);
					}
				}
				if (is_boot || is_anchor || has_nonzero_steps) {
					printk("  %s\n", line_scratch);
					if (has_nonzero_steps) {
						prev_sensor_line[0] = '\0';
					}
					if ((++printed % 6U) == 0U) {
						k_msleep(8);
					}
				} else if (strstr(line_scratch, "\"type\":\"sensor\"") != NULL) {
					strncpy(prev_sensor_line, line_scratch,
						sizeof(prev_sensor_line) - 1U);
					prev_sensor_line[sizeof(prev_sensor_line) - 1U] = '\0';
				}
				line_len = 0U;
			} else if (line_len < (sizeof(line_scratch) - 1U)) {
				line_scratch[line_len++] = c;
			}
		}
	}

	(void)fs_close(&f);
	(void)k_mutex_unlock(&flog_mutex);
	printk("--- End of %s summary (%u lines) ---\n\n", path, (unsigned int)printed);
}
