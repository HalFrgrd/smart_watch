/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * LittleFS Self-Describing Binary HSSF v1 Logger (`/lfs/bNNNNN_SSS.hssf`)
 * on 16 MB External NOR Flash (`sensor_lfs_partition` on U6 W25Q512JVEIQ)
 */

#include "managers/flash_log.h"
#include "build_info.h"
#include "hal/imu_mag_ll.h"
#include "managers/sports_mgr.h"
#include "managers/time_mgr.h"

#define HSSF_STATIC
#define HSSF_IMPLEMENTATION
#include "hssf.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/fs/fs.h>
#include <zephyr/fs/littlefs.h>
#include <zephyr/kernel.h>
#include <zephyr/pm/device_runtime.h>
#include <zephyr/settings/settings.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#define BOOT_ID_SETTINGS_KEY "sw/boot_id"
#define LFS_MOUNT_POINT      "/lfs"
#define HSSF_SEG_MAX_BYTES   (256U * 1024U)          /* ~4.5 days of 1-min HSSF per file */
#define HSSF_MAX_TOTAL_BYTES (14U * 1024U * 1024U)   /* 14 MB cap (~250 days, 2 MB LFS headroom) */
#define MAX_HSSF_SEGS        384U                    /* Sorted in-RAM segment directory */
#define WRITER_BUF_BYTES     2048U                   /* ~50 min coalescing buffer per CRC block */
#define READ_CACHE_BYTES     2048U                   /* Sequential block read cache */

#define HW_DEVICE_DESC \
	"HalFgrd,rev13smartwatch,nrf54l15,bmi270imu,sht41env,bmm150mag,npm1300pmic,w25q512jv"

struct HSSF_PACKED hssf_rec_sht41 {
	int64_t  ts;
	int16_t  temp_c_x100;
	uint16_t rh_pct_x100;
};

struct HSSF_PACKED hssf_rec_bmi270_steps {
	int64_t  ts;
	uint16_t steps;
	uint8_t  activity;
	uint8_t  dur_s;
};

struct HSSF_PACKED hssf_rec_npm1300_power {
	int64_t  ts;
	uint16_t vbat_mv;
	uint8_t  soc_pct;
	uint8_t  usb_present;
};

struct HSSF_PACKED hssf_rec_sports_event {
	int64_t  ts;
	uint32_t session_id;
	char     event[8]; /* Zero-padded: START, PAUSE, RESUME, END, DISCARD */
};

struct HSSF_PACKED hssf_rec_sports_hr {
	int64_t  ts;
	uint32_t session_id;
	uint8_t  avg_bpm;
	uint8_t  min_bpm;
	uint8_t  max_bpm;
	uint8_t  samples;
};

static const struct hssf_rec_def watch_hssf_defs[] = {
	{
		.id = HSSF_REC_SHT41,
		.payload_len = sizeof(struct hssf_rec_sht41),
		.schema = "sht41;ts:i64;temp_c_x100:i16;rh_pct_x100:u16",
	},
	{
		.id = HSSF_REC_BMI270_STEPS,
		.payload_len = sizeof(struct hssf_rec_bmi270_steps),
		.schema = "bmi270_steps;ts:i64;steps:u16;activity:u8;dur_s:u8",
	},
	{
		.id = HSSF_REC_NPM1300_POWER,
		.payload_len = sizeof(struct hssf_rec_npm1300_power),
		.schema = "npm1300_power;ts:i64;vbat_mv:u16;soc_pct:u8;usb_present:bool",
	},
	{
		.id = HSSF_REC_SPORTS_EVENT,
		.payload_len = sizeof(struct hssf_rec_sports_event),
		.schema = "sports_session_event;ts:i64;session_id:u32;event:char[8]",
	},
	{
		.id = HSSF_REC_SPORTS_HR,
		.payload_len = sizeof(struct hssf_rec_sports_hr),
		.schema = "sports_session_hr;ts:i64;session_id:u32;avg_bpm:u8;min_bpm:u8;max_bpm:u8;samples:u8",
	},
};

FS_LITTLEFS_DECLARE_DEFAULT_CONFIG(sensor_lfs_cfg);
static struct fs_mount_t sensor_lfs_mnt = {
	.type = FS_LITTLEFS,
	.fs_data = &sensor_lfs_cfg,
	.storage_dev = (void *)PARTITION_ID(sensor_lfs_partition),
	.mnt_point = LFS_MOUNT_POINT,
};

struct lfs_write_ctx {
	char             path[36];
	uint16_t         boot_id;
	uint16_t         file_seq;
	uint32_t         bytes_written;
	struct fs_file_t batch_file;
	bool             batch_open;
	uint32_t         batch_bytes;
};

struct lfs_buffered_reader {
	struct fs_file_t file;
	uint32_t         base_off;
	uint16_t         valid_len;
};

static const struct device *const sqspi_dev = DEVICE_DT_GET(DT_NODELABEL(sqspi));
static const struct device *const ext_flash_dev = DEVICE_DT_GET(DT_NODELABEL(w25q512jv));

static void ext_flash_burst_begin(void)
{
	if (device_is_ready(sqspi_dev)) {
		(void)pm_device_runtime_get(sqspi_dev);
	}
	if (device_is_ready(ext_flash_dev)) {
		(void)pm_device_runtime_get(ext_flash_dev);
	}
}

static void ext_flash_burst_end(void)
{
	if (device_is_ready(ext_flash_dev)) {
		(void)pm_device_runtime_put(ext_flash_dev);
	}
	if (device_is_ready(sqspi_dev)) {
		(void)pm_device_runtime_put(sqspi_dev);
	}
}

#define FLOG_INIT_STACK_SIZE 4096U
static K_THREAD_STACK_DEFINE(flog_init_stack, FLOG_INIT_STACK_SIZE);
static struct k_thread flog_init_thread;
static void (*flog_ready_cb)(void);

static K_MUTEX_DEFINE(flog_mutex);
static bool flog_ready;
static bool flog_mounting;
static bool active_writer_open;
static bool active_has_summary;
static uint32_t active_last_summary_recs;
static char hw_device_id[17] = "REV13NRF54L15";
static uint16_t cur_boot_id = 1U;
static uint16_t active_file_seq;
static uint32_t cached_total_log_bytes;
static uint32_t cached_fs_used_kb;
static uint32_t cached_fs_total_kb;

/* Sorted segment table (`boot_id`, `file_seq`) */
static struct flash_log_seg_info segs[MAX_HSSF_SEGS];
static uint16_t seg_count;

/* Active HSSF writer + 2 KB SRAM coalescing buffer */
static struct hssf_writer active_writer;
static struct lfs_write_ctx active_wctx;
static uint8_t writer_buf[WRITER_BUF_BYTES];

/* Shared static directory / reader / BLE sync caches (protected by `flog_mutex`) */
static struct fs_dirent dir_entry_buf;
static uint8_t io_scratch[1024];
static uint8_t read_cache_buf[READ_CACHE_BYTES];
static uint16_t read_cache_boot = UINT16_MAX;
static uint16_t read_cache_seq = UINT16_MAX;
static uint32_t read_cache_base_off;
static uint16_t read_cache_len;

static void invalidate_read_cache_locked(void)
{
	read_cache_boot = UINT16_MAX;
	read_cache_seq = UINT16_MAX;
	read_cache_base_off = 0U;
	read_cache_len = 0U;
}

static void init_hw_device_id(void)
{
	uint8_t uid[8] = { 0 };
	ssize_t n = hwinfo_get_device_id(uid, sizeof(uid));

	if (n > 0) {
		size_t pos = 0U;

		for (ssize_t i = 0; i < n && (pos + 2U) < sizeof(hw_device_id); i++) {
			pos += (size_t)snprintf(&hw_device_id[pos],
						sizeof(hw_device_id) - pos,
						"%02X", uid[i]);
		}
	}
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

static void format_hssf_path(uint16_t boot_id, uint16_t file_seq, char *out, size_t cap)
{
	snprintf(out, cap, "%s/b%05u_%03u.hssf",
		 LFS_MOUNT_POINT, (unsigned int)boot_id, (unsigned int)(file_seq % 1000U));
}

static bool parse_hssf_filename(const char *name, uint16_t *boot_out, uint16_t *seq_out)
{
	if (name[0] != 'b') {
		return false;
	}
	char *endp = NULL;
	unsigned long b = strtoul(name + 1, &endp, 10);

	if (endp == (name + 1) || *endp != '_' || b > 65535UL) {
		return false;
	}
	const char *s_start = endp + 1;
	unsigned long s = strtoul(s_start, &endp, 10);

	if (endp == s_start || strcmp(endp, ".hssf") != 0 || s > 65535UL) {
		return false;
	}
	*boot_out = (uint16_t)b;
	*seq_out = (uint16_t)s;
	return true;
}

static int seg_key_cmp(uint16_t b1, uint16_t s1, uint16_t b2, uint16_t s2)
{
	if (b1 != b2) {
		return (b1 < b2) ? -1 : 1;
	}
	if (s1 != s2) {
		return (s1 < s2) ? -1 : 1;
	}
	return 0;
}

static void estimate_fs_usage_locked(void)
{
	const uint32_t blk_sz = 65536U;
	uint32_t total_kb = (uint32_t)(PARTITION_SIZE(sensor_lfs_partition) / 1024U);
	uint32_t blocks = 2U; /* Root directory metadata pair */

	for (size_t i = 0U; i < seg_count; i++) {
		if (segs[i].size > 0U) {
			blocks += (segs[i].size + blk_sz - 1U) / blk_sz;
		}
	}

	uint32_t used_kb = blocks * (blk_sz / 1024U);

	if (used_kb > total_kb) {
		used_kb = total_kb;
	}
	cached_fs_total_kb = total_kb;
	cached_fs_used_kb = used_kb;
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

static void upsert_segment_locked(uint16_t boot_id, uint16_t file_seq, uint32_t size)
{
	size_t pos = 0U;

	while (pos < seg_count) {
		int cmp = seg_key_cmp(segs[pos].boot_id, segs[pos].file_seq, boot_id, file_seq);

		if (cmp == 0) {
			if (size >= segs[pos].size) {
				cached_total_log_bytes += (size - segs[pos].size);
			} else {
				cached_total_log_bytes -= (segs[pos].size - size);
			}
			segs[pos].size = size;
			return;
		}
		if (cmp > 0) {
			break;
		}
		pos++;
	}

	if (seg_count >= MAX_HSSF_SEGS) {
		/* Drop oldest entry in table after unlinking from /lfs */
		char old_path[36];

		format_hssf_path(segs[0].boot_id, segs[0].file_seq, old_path, sizeof(old_path));
		(void)fs_unlink(old_path);
		if (cached_total_log_bytes >= segs[0].size) {
			cached_total_log_bytes -= segs[0].size;
		} else {
			cached_total_log_bytes = 0U;
		}
		memmove(&segs[0], &segs[1], (seg_count - 1U) * sizeof(segs[0]));
		seg_count--;
		if (pos > 0U) {
			pos--;
		}
	}

	if (pos < seg_count) {
		memmove(&segs[pos + 1U], &segs[pos], (seg_count - pos) * sizeof(segs[0]));
	}
	segs[pos].boot_id = boot_id;
	segs[pos].file_seq = file_seq;
	segs[pos].size = size;
	seg_count++;
	cached_total_log_bytes += size;
}

static void prune_oldest_if_needed_locked(void)
{
	while (seg_count > 1U &&
	       (cached_total_log_bytes > HSSF_MAX_TOTAL_BYTES ||
		seg_count >= (MAX_HSSF_SEGS - 1U))) {
		char old_path[36];

		format_hssf_path(segs[0].boot_id, segs[0].file_seq, old_path, sizeof(old_path));
		(void)fs_unlink(old_path);
		if (cached_total_log_bytes >= segs[0].size) {
			cached_total_log_bytes -= segs[0].size;
		} else {
			cached_total_log_bytes = 0U;
		}
		memmove(&segs[0], &segs[1], (seg_count - 1U) * sizeof(segs[0]));
		seg_count--;
	}
}

static int lfs_batch_begin_locked(struct lfs_write_ctx *wctx)
{
	if (wctx->batch_open) {
		return 0;
	}
	fs_file_t_init(&wctx->batch_file);
	int rc = fs_open(&wctx->batch_file, wctx->path,
			 FS_O_CREATE | FS_O_WRITE | FS_O_APPEND);

	if (rc < 0) {
		printk("[FLOG][ERR] batch open %s failed (%d)\n", wctx->path, rc);
		return rc;
	}
	wctx->batch_open = true;
	wctx->batch_bytes = 0U;
	return 0;
}

static int lfs_batch_end_locked(struct lfs_write_ctx *wctx)
{
	if (!wctx->batch_open) {
		return 0;
	}
	int cl = fs_close(&wctx->batch_file);

	wctx->batch_open = false;
	if (cl < 0) {
		printk("[FLOG][ERR] batch close %s failed (%d)\n", wctx->path, cl);
		wctx->batch_bytes = 0U;
		return cl;
	}
	if (wctx->batch_bytes > 0U) {
		wctx->bytes_written += wctx->batch_bytes;
		wctx->batch_bytes = 0U;
		upsert_segment_locked(wctx->boot_id, wctx->file_seq, wctx->bytes_written);
		invalidate_read_cache_locked();
	}
	return 0;
}

static int lfs_hssf_write_cb(void *ctx, const void *data, size_t len)
{
	struct lfs_write_ctx *wctx = (struct lfs_write_ctx *)ctx;

	if (len == 0U) {
		return 0;
	}

	if (wctx->batch_open) {
		ssize_t wr = fs_write(&wctx->batch_file, data, len);

		if (wr < 0 || (size_t)wr != len) {
			printk("[FLOG][ERR] batch write %s failed (wr=%d)\n",
			       wctx->path, (int)wr);
			return -1;
		}
		wctx->batch_bytes += (uint32_t)len;
		return 0;
	}

	struct fs_file_t f;

	fs_file_t_init(&f);
	int rc = fs_open(&f, wctx->path, FS_O_CREATE | FS_O_WRITE | FS_O_APPEND);

	if (rc < 0) {
		printk("[FLOG][ERR] open %s failed (%d)\n", wctx->path, rc);
		return rc;
	}

	ssize_t wr = fs_write(&f, data, len);
	int cl = fs_close(&f);

	if (wr < 0 || (size_t)wr != len || cl < 0) {
		printk("[FLOG][ERR] write %s failed (wr=%d cl=%d)\n",
		       wctx->path, (int)wr, cl);
		return -1;
	}

	wctx->bytes_written += (uint32_t)len;
	upsert_segment_locked(wctx->boot_id, wctx->file_seq, wctx->bytes_written);
	invalidate_read_cache_locked();
	return 0;
}

static int lfs_buffered_read_cb(void *ctx, uint32_t offset, void *out, size_t len, size_t *actual)
{
	struct lfs_buffered_reader *br = (struct lfs_buffered_reader *)ctx;
	uint8_t *dst = (uint8_t *)out;
	size_t copied = 0U;

	while (copied < len) {
		uint32_t cur = offset + (uint32_t)copied;

		if (br->valid_len > 0U &&
		    cur >= br->base_off &&
		    cur < (br->base_off + br->valid_len)) {
			uint32_t rel = cur - br->base_off;
			size_t avail = (size_t)(br->valid_len - rel);
			size_t take = (len - copied < avail) ? (len - copied) : avail;

			memcpy(dst + copied, &read_cache_buf[rel], take);
			copied += take;
			continue;
		}

		if (fs_seek(&br->file, (off_t)cur, FS_SEEK_SET) != 0) {
			break;
		}
		ssize_t n = fs_read(&br->file, read_cache_buf, READ_CACHE_BYTES);

		if (n <= 0) {
			br->valid_len = 0U;
			break;
		}
		br->base_off = cur;
		br->valid_len = (uint16_t)n;
	}

	*actual = copied;
	return 0;
}

/* =========================================================================
 * Segment Directory Scan, Stub Cleanup, & Active Segment Lifecycle
 * ========================================================================= */
static void scan_hssf_segments_locked(void)
{
	struct fs_dir_t dir;

	fs_dir_t_init(&dir);
	seg_count = 0U;
	cached_total_log_bytes = 0U;

	if (fs_opendir(&dir, LFS_MOUNT_POINT) != 0) {
		return;
	}

	while (fs_readdir(&dir, &dir_entry_buf) == 0 && dir_entry_buf.name[0] != '\0') {
		uint16_t b = 0U;
		uint16_t s = 0U;

		if (dir_entry_buf.type == FS_DIR_ENTRY_FILE &&
		    parse_hssf_filename(dir_entry_buf.name, &b, &s)) {
			upsert_segment_locked(b, s, (uint32_t)dir_entry_buf.size);
		}
	}
	(void)fs_closedir(&dir);
}

/*
 * Unlinks recent previous-boot stub segments that contain zero user sensor records
 * (e.g. header-only, 0-byte, or time_sync/checkpoint-only files left by rapid flashes/resets).
 * Scans only the most recent 6 segments so older historical files aren't re-parsed every boot.
 */
static void cleanup_empty_stubs_locked(void)
{
	const size_t max_recent = 6U;
	uint16_t removed = 0U;
	size_t i = (seg_count > max_recent) ? (seg_count - max_recent) : 0U;

	while (i < seg_count) {
		struct flash_log_seg_info *seg = &segs[i];

		if (seg->boot_id >= cur_boot_id || seg->size > 4096U) {
			i++;
			continue;
		}

		char path[36];

		format_hssf_path(seg->boot_id, seg->file_seq, path, sizeof(path));

		bool provably_empty = (seg->size == 0U);

		if (!provably_empty) {
			struct lfs_buffered_reader br = { 0 };

			fs_file_t_init(&br.file);
			if (fs_open(&br.file, path, FS_O_READ) != 0) {
				i++;
				continue;
			}

			struct hssf_reader r;
			int rc = hssf_reader_open(&r, lfs_buffered_read_cb, &br,
						  seg->size, io_scratch, sizeof(io_scratch));
			if (rc == HSSF_OK) {
				bool has_user_record = false;
				struct hssf_record rec;
				int next_rc;

				while ((next_rc = hssf_reader_next(&r, &rec, io_scratch,
								   sizeof(io_scratch))) == HSSF_OK) {
					if (rec.id >= HSSF_USER_ID_MIN) {
						has_user_record = true;
						break;
					}
				}
				/* Only unlink if header is valid, scan reached clean EOF, and 0 user records exist */
				if (!has_user_record && next_rc == HSSF_EOF && !r.truncated) {
					provably_empty = true;
				}
			}
			(void)fs_close(&br.file);
		}

		if (provably_empty) {
			if (fs_unlink(path) == 0) {
				if (cached_total_log_bytes >= seg->size) {
					cached_total_log_bytes -= seg->size;
				} else {
					cached_total_log_bytes = 0U;
				}
				if ((i + 1U) < seg_count) {
					memmove(&segs[i], &segs[i + 1U],
						(seg_count - i - 1U) * sizeof(segs[0]));
				}
				seg_count--;
				removed++;
				continue;
			}
		}
		i++;
	}

	invalidate_read_cache_locked();
	if (removed > 0U) {
		printk("[FLOG] Cleaned up %u empty stub segment(s)\n", (unsigned int)removed);
	}
}

static int open_active_segment_locked(uint16_t file_seq)
{
	prune_oldest_if_needed_locked();

	memset(&active_wctx, 0, sizeof(active_wctx));
	active_file_seq = file_seq;
	active_wctx.boot_id = cur_boot_id;
	active_wctx.file_seq = file_seq;
	active_wctx.bytes_written = 0U;
	format_hssf_path(cur_boot_id, file_seq, active_wctx.path, sizeof(active_wctx.path));

	struct hssf_writer_cfg cfg = {
		.device_id = hw_device_id,
		.boot_id = cur_boot_id,
		.file_seq = file_seq,
		.fw_ver = build_info_git_hash(),
		.device_description = HW_DEVICE_DESC,
		.rel_time_units = "ms",
		.tz_offset_mins = time_mgr_get_tz_offset_min(),
		.records = watch_hssf_defs,
		.record_count = ARRAY_SIZE(watch_hssf_defs),
		.buf = writer_buf,
		.buf_cap = sizeof(writer_buf),
		.write_fn = lfs_hssf_write_cb,
		.ctx = &active_wctx,
	};

	int rc = hssf_writer_open(&active_writer, &cfg);

	if (rc != HSSF_OK) {
		active_writer_open = false;
		active_has_summary = false;
		active_last_summary_recs = 0U;
		return -EIO;
	}
	active_writer_open = true;
	active_has_summary = false;
	active_last_summary_recs = 0U;

	/* Anchor initial UTC epoch immediately if wall clock is already valid (RTC / BLE) */
	enum watch_time_source tsrc = time_mgr_get_source();

	if (tsrc != WATCH_TIME_SRC_UNSET) {
		int64_t utc_ms = time_mgr_get_utc_epoch_ms();

		if (utc_ms >= 1700000000000LL) {
			int64_t up_ms = k_uptime_get();

			(void)hssf_writer_time_sync(&active_writer, up_ms, utc_ms,
						    time_src_str((uint8_t)tsrc));
		}
	}
	return 0;
}

static int rotate_if_needed_locked(size_t upcoming_bytes)
{
	if (!active_writer_open) {
		return open_active_segment_locked(active_file_seq);
	}

	uint32_t projected = active_wctx.bytes_written +
			     (uint32_t)active_writer.buf_used +
			     (uint32_t)upcoming_bytes + 80U;

	if (projected <= HSSF_SEG_MAX_BYTES) {
		return 0;
	}

	int64_t now_ms = k_uptime_get();
	int64_t utc_ms = (time_mgr_get_source() != WATCH_TIME_SRC_UNSET)
				 ? time_mgr_get_utc_epoch_ms()
				 : 0LL;

	if (lfs_batch_begin_locked(&active_wctx) == 0) {
		(void)hssf_writer_close(&active_writer, now_ms, utc_ms, "ROTATE");
		(void)lfs_batch_end_locked(&active_wctx);
	} else {
		(void)hssf_writer_close(&active_writer, now_ms, utc_ms, "ROTATE");
	}
	active_writer_open = false;
	int rc = open_active_segment_locked((uint16_t)(active_file_seq + 1U));

	refresh_fs_statvfs_locked();
	return rc;
}

static int flush_active_locked(bool refresh_statvfs)
{
	if (!flog_ready || !active_writer_open) {
		return 0;
	}
	int rc = hssf_writer_flush(&active_writer, k_uptime_get());

	if (refresh_statvfs) {
		refresh_fs_statvfs_locked();
	}
	return (rc == HSSF_OK) ? 0 : -EIO;
}

/* =========================================================================
 * Public API
 * ========================================================================= */
static int flash_log_init_internal(void (*on_ready_cb)(void))
{
	int64_t t_start = k_uptime_get();

	init_hw_device_id();

	ext_flash_burst_begin();

	int64_t t0 = k_uptime_get();
	int rc = fs_mount(&sensor_lfs_mnt);
	int64_t t_mnt = k_uptime_get() - t0;

	if (rc < 0) {
		(void)k_mutex_lock(&flog_mutex, K_FOREVER);
		flog_mounting = false;
		(void)k_mutex_unlock(&flog_mutex);
		ext_flash_burst_end();
		printk("[FLOG][ERR] LittleFS mount %s failed (%d) after %lld ms\n",
		       LFS_MOUNT_POINT, rc, (long long)t_mnt);
		return rc;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	int64_t t1 = k_uptime_get();

	scan_hssf_segments_locked();
	int64_t t_scan = k_uptime_get() - t1;

	/*
	 * Monotonic boot_id: take max(saved_zms_boot_id, highest_lfs_boot_id) + 1 so an
	 * internal RRAM wipe (`--allow-erase-all`) can never rewind boot_id and collide
	 * with older archived segments on external flash.
	 */
	uint16_t saved_id = 0U;

	if (IS_ENABLED(CONFIG_SETTINGS)) {
		(void)settings_load_one(BOOT_ID_SETTINGS_KEY, &saved_id, sizeof(saved_id));
	}
	uint16_t max_lfs_id = (seg_count > 0U) ? segs[seg_count - 1U].boot_id : 0U;
	uint16_t base_id = (max_lfs_id > saved_id) ? max_lfs_id : saved_id;

	cur_boot_id = (uint16_t)(base_id + 1U);
	if (cur_boot_id == 0U) {
		cur_boot_id = 1U;
	}
	if (IS_ENABLED(CONFIG_SETTINGS)) {
		(void)settings_save_one(BOOT_ID_SETTINGS_KEY, &cur_boot_id, sizeof(cur_boot_id));
	}

	int64_t t2 = k_uptime_get();

	(void)open_active_segment_locked(0U);
	int64_t t_open = k_uptime_get() - t2;

	/* Prune empty previous-boot stubs before backfill scans the most recent segments */
	int64_t t3 = k_uptime_get();

	cleanup_empty_stubs_locked();
	int64_t t_clean = k_uptime_get() - t3;

	estimate_fs_usage_locked();
	flog_ready = true;
	flog_mounting = false;
	(void)k_mutex_unlock(&flog_mutex);

	/* Backfill 24h env/battery & recent sports history while sQSPI burst lock is already held */
	if (on_ready_cb != NULL) {
		on_ready_cb();
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	uint16_t f_cnt = seg_count;
	uint32_t f_sz = active_wctx.bytes_written;
	uint32_t r_cnt = active_writer.record_count;
	uint32_t u_kb = cached_fs_used_kb;
	uint32_t t_kb = cached_fs_total_kb;

	(void)k_mutex_unlock(&flog_mutex);

	ext_flash_burst_end();

	int64_t t_total = k_uptime_get() - t_start;

	printk("[FLOG] HSSF v1 %s ready in %lld ms (mnt=%lld scan=%lld open=%lld clean=%lld) | "
	       "id=%s fw[%s] boot=#%u | segs=%u (~%u/%u KB) | b%05u_000.hssf (%u B, recs=%u)\n",
	       LFS_MOUNT_POINT, (long long)t_total, (long long)t_mnt, (long long)t_scan,
	       (long long)t_open, (long long)t_clean,
	       hw_device_id, build_info_git_hash(),
	       (unsigned int)cur_boot_id, (unsigned int)f_cnt, u_kb, t_kb,
	       (unsigned int)cur_boot_id, f_sz, r_cnt);
	return 0;
}

static void flog_init_thread_entry(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);
	(void)flash_log_init_internal(flog_ready_cb);
}

int flash_log_init(void)
{
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	flog_mounting = true;
	(void)k_mutex_unlock(&flog_mutex);
	return flash_log_init_internal(NULL);
}

int flash_log_init_async(void (*on_ready_cb)(void))
{
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	if (flog_ready || flog_mounting) {
		(void)k_mutex_unlock(&flog_mutex);
		return 0;
	}
	flog_mounting = true;
	flog_ready_cb = on_ready_cb;
	(void)k_mutex_unlock(&flog_mutex);

	k_thread_create(&flog_init_thread, flog_init_stack,
			K_THREAD_STACK_SIZEOF(flog_init_stack),
			flog_init_thread_entry, NULL, NULL, NULL,
			K_LOWEST_APPLICATION_THREAD_PRIO, 0, K_NO_WAIT);
	k_thread_name_set(&flog_init_thread, "flog_init");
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

	int64_t ts_ms = k_uptime_get();
	int32_t t100 = CLAMP((int32_t)lroundf(temp_c * 100.0f), -4000, 12500);
	int32_t h100 = CLAMP((int32_t)lroundf(rh_pct * 100.0f), 0, 10000);

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);

	int rc = rotate_if_needed_locked(48U);
	uint32_t before_written = active_wctx.bytes_written;

	if (rc == 0) {
		struct hssf_rec_npm1300_power pwr = {
			.ts = ts_ms,
			.vbat_mv = vbat_mv,
			.soc_pct = (soc_pct > 100U) ? 100U : soc_pct,
			.usb_present = vbus_present ? 1U : 0U,
		};
		rc = hssf_writer_append(&active_writer, HSSF_REC_NPM1300_POWER,
					&pwr, sizeof(pwr));
	}
	if (rc == HSSF_OK) {
		struct hssf_rec_bmi270_steps st = {
			.ts = ts_ms,
			.steps = steps_delta,
			.activity = activity,
			.dur_s = duration_s,
		};
		rc = hssf_writer_append(&active_writer, HSSF_REC_BMI270_STEPS,
					&st, sizeof(st));
	}
	if (rc == HSSF_OK && env_valid) {
		struct hssf_rec_sht41 env = {
			.ts = ts_ms,
			.temp_c_x100 = (int16_t)t100,
			.rh_pct_x100 = (uint16_t)h100,
		};
		rc = hssf_writer_append(&active_writer, HSSF_REC_SHT41,
					&env, sizeof(env));
	}

	bool did_flush = (active_wctx.bytes_written != before_written);

	if (did_flush) {
		refresh_fs_statvfs_locked();
	}
	(void)k_mutex_unlock(&flog_mutex);

	if (did_flush) {
		time_mgr_save_now();
	}
	return (rc == HSSF_OK) ? 0 : -EIO;
}

int flash_log_append_time_sync(int64_t unix_utc_ms, uint8_t time_src)
{
	if (!flog_ready) {
		return -ENODEV;
	}
	if (unix_utc_ms < 1700000000000LL) {
		return 0;
	}

	int64_t ts_ms = k_uptime_get();

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	int rc = rotate_if_needed_locked(40U);

	if (rc == 0) {
		rc = hssf_writer_time_sync(&active_writer, ts_ms, unix_utc_ms,
					   time_src_str(time_src));
	}
	(void)k_mutex_unlock(&flog_mutex);
	return (rc == HSSF_OK) ? 0 : -EIO;
}

int flash_log_append_sports_event(uint32_t session_id, const char *event)
{
	if (!flog_ready || event == NULL) {
		return -EINVAL;
	}

	int64_t ts_ms = k_uptime_get();
	struct hssf_rec_sports_event rec;

	memset(&rec, 0, sizeof(rec));
	rec.ts = ts_ms;
	rec.session_id = session_id;
	size_t n = strlen(event);

	memcpy(rec.event, event, (n < sizeof(rec.event)) ? n : sizeof(rec.event));

	bool force_flush = (strcmp(event, "END") == 0 || strcmp(event, "DISCARD") == 0);

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	int rc = rotate_if_needed_locked(sizeof(rec) + 4U);
	uint32_t before_written = active_wctx.bytes_written;

	if (rc == 0) {
		rc = hssf_writer_append(&active_writer, HSSF_REC_SPORTS_EVENT,
					&rec, sizeof(rec));
	}
	if (rc == HSSF_OK && force_flush) {
		if (flush_active_locked(false) != 0) {
			rc = HSSF_ERR_IO;
		}
	}
	bool did_flush = (active_wctx.bytes_written != before_written);

	(void)k_mutex_unlock(&flog_mutex);

	if (did_flush || force_flush) {
		time_mgr_save_now();
	}
	return (rc == HSSF_OK) ? 0 : -EIO;
}

int flash_log_append_sports_hr(uint32_t session_id, uint8_t avg_bpm,
			       uint8_t min_bpm, uint8_t max_bpm, uint8_t samples)
{
	if (!flog_ready) {
		return -ENODEV;
	}

	struct hssf_rec_sports_hr rec = {
		.ts = k_uptime_get(),
		.session_id = session_id,
		.avg_bpm = avg_bpm,
		.min_bpm = min_bpm,
		.max_bpm = max_bpm,
		.samples = samples,
	};

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	int rc = rotate_if_needed_locked(sizeof(rec) + 4U);
	uint32_t before_written = active_wctx.bytes_written;

	if (rc == 0) {
		rc = hssf_writer_append(&active_writer, HSSF_REC_SPORTS_HR,
					&rec, sizeof(rec));
	}
	bool did_flush = (active_wctx.bytes_written != before_written);

	if (did_flush) {
		refresh_fs_statvfs_locked();
	}
	(void)k_mutex_unlock(&flog_mutex);

	if (did_flush) {
		time_mgr_save_now();
	}
	return (rc == HSSF_OK) ? 0 : -EIO;
}

int flash_log_flush(void)
{
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	int rc = flush_active_locked(false);

	(void)k_mutex_unlock(&flog_mutex);
	return rc;
}

int flash_log_checkpoint_summary(const char *reason)
{
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	int rc = 0;

	if (flog_ready && active_writer_open) {
		if (!active_has_summary ||
		    active_writer.record_count != active_last_summary_recs ||
		    active_writer.buf_used > 0U) {
			int64_t now_ms = k_uptime_get();
			int64_t utc_ms = (time_mgr_get_source() != WATCH_TIME_SRC_UNSET)
						 ? time_mgr_get_utc_epoch_ms()
						 : 0LL;

			int brc = lfs_batch_begin_locked(&active_wctx);
			int hrc = hssf_writer_close(&active_writer, now_ms, utc_ms,
						    (reason != NULL) ? reason : "CHKPT");
			int erc = (brc == 0) ? lfs_batch_end_locked(&active_wctx) : 0;

			if (hrc != HSSF_OK || erc != 0) {
				rc = -EIO;
			} else {
				active_has_summary = true;
				active_last_summary_recs = active_writer.record_count;
			}
		}
	}
	(void)k_mutex_unlock(&flog_mutex);
	return rc;
}

int flash_log_close_shutdown(const char *reason)
{
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	int rc = 0;

	if (flog_ready && active_writer_open) {
		int64_t now_ms = k_uptime_get();
		int64_t utc_ms = (time_mgr_get_source() != WATCH_TIME_SRC_UNSET)
					 ? time_mgr_get_utc_epoch_ms()
					 : 0LL;

		int brc = lfs_batch_begin_locked(&active_wctx);
		int hrc = hssf_writer_close(&active_writer, now_ms, utc_ms,
					    (reason != NULL) ? reason : "SHUTDWN");
		int erc = (brc == 0) ? lfs_batch_end_locked(&active_wctx) : 0;

		if (hrc != HSSF_OK || erc != 0) {
			rc = -EIO;
		} else {
			active_has_summary = true;
			active_last_summary_recs = active_writer.record_count;
		}
		active_writer_open = false;
	}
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
	out->mounting = flog_mounting;
	out->boot_id = cur_boot_id;
	out->file_count = seg_count;
	out->max_files = MAX_HSSF_SEGS;
	out->active_file_seq = active_file_seq;
	out->active_file_bytes = active_wctx.bytes_written;
	out->total_log_bytes = cached_total_log_bytes;
	out->fs_used_kb = cached_fs_used_kb;
	out->fs_total_kb = cached_fs_total_kb;
	out->record_count = active_writer.record_count;
	out->buffered_bytes = active_writer_open ? (uint16_t)active_writer.buf_used : 0U;
	(void)k_mutex_unlock(&flog_mutex);
}

void flash_log_refresh_stats(void)
{
	if (!flog_ready) {
		return;
	}
	ext_flash_burst_begin();
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	refresh_fs_statvfs_locked();
	(void)k_mutex_unlock(&flog_mutex);
	ext_flash_burst_end();
}

/* =========================================================================
 * Fast Binary 24h Watch-Face / Sensor-App History Reload
 * ========================================================================= */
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

	ext_flash_burst_begin();
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	invalidate_read_cache_locked();

	uint32_t target_bytes = (uint32_t)max_samples * 52U + 4096U;
	uint32_t accum_bytes = 0U;
	size_t start_seg = seg_count;

	while (start_seg > 0U && accum_bytes < target_bytes) {
		start_seg--;
		accum_bytes += segs[start_seg].size;
	}

	size_t ring_head = 0U;
	size_t ring_cnt = 0U;
	uint8_t latest_soc = 0xFFU;
	uint8_t rec_buf[64];

	for (size_t i = start_seg; i < seg_count; i++) {
		char path[36];

		format_hssf_path(segs[i].boot_id, segs[i].file_seq, path, sizeof(path));
		struct lfs_buffered_reader br = { 0 };

		fs_file_t_init(&br.file);
		if (fs_open(&br.file, path, FS_O_READ) != 0) {
			continue;
		}

		struct hssf_reader r;

		if (hssf_reader_open(&r, lfs_buffered_read_cb, &br,
				     segs[i].size, io_scratch, sizeof(io_scratch)) == HSSF_OK) {
			if (i == start_seg && accum_bytes > target_bytes) {
				uint32_t excess = accum_bytes - target_bytes;

				if (segs[i].size > excess + r.data_offset) {
					uint32_t tail_want = segs[i].size - excess;

					(void)hssf_reader_seek_tail(&r, tail_want,
								    io_scratch, sizeof(io_scratch));
				}
			}

			struct hssf_record rec;

			while (hssf_reader_next(&r, &rec, rec_buf, sizeof(rec_buf)) == HSSF_OK) {
				if (rec.id == HSSF_REC_NPM1300_POWER &&
				    rec.len >= sizeof(struct hssf_rec_npm1300_power)) {
					struct hssf_rec_npm1300_power pwr;

					memcpy(&pwr, rec.payload, sizeof(pwr));
					latest_soc = (pwr.soc_pct <= 100U) ? pwr.soc_pct : 0xFFU;
				} else if (rec.id == HSSF_REC_SHT41 &&
					   rec.len >= sizeof(struct hssf_rec_sht41)) {
					struct hssf_rec_sht41 env;

					memcpy(&env, rec.payload, sizeof(env));
					int32_t tx10 = (env.temp_c_x100 >= 0)
							       ? ((env.temp_c_x100 + 5) / 10)
							       : ((env.temp_c_x100 - 5) / 10);
					int32_t rhi = (env.rh_pct_x100 + 50U) / 100U;

					temp_x10_out[ring_head] = (int16_t)CLAMP(tx10, -400, 1250);
					rh_out[ring_head] = (uint8_t)CLAMP(rhi, 0, 100);
					if (soc_out != NULL) {
						soc_out[ring_head] = latest_soc;
					}
					ring_head = (ring_head + 1U) % max_samples;
					if (ring_cnt < max_samples) {
						ring_cnt++;
					}
				}
			}
		}
		(void)fs_close(&br.file);
	}

	invalidate_read_cache_locked();
	(void)k_mutex_unlock(&flog_mutex);
	ext_flash_burst_end();

	if (ring_cnt == max_samples && ring_head != 0U) {
		reverse_env_slice(temp_x10_out, rh_out, soc_out, 0U, ring_head - 1U);
		reverse_env_slice(temp_x10_out, rh_out, soc_out, ring_head, max_samples - 1U);
		reverse_env_slice(temp_x10_out, rh_out, soc_out, 0U, max_samples - 1U);
	}
	return ring_cnt;
}

/* =========================================================================
 * Compact Recent Sports Workout Cache (`/lfs/sports_hist.bin`)
 * ========================================================================= */
#define SPORTS_HIST_PATH    LFS_MOUNT_POINT "/sports_hist.bin"
#define SPORTS_HIST_TMP     LFS_MOUNT_POINT "/sports_hist.tmp"
#define SPORTS_HIST_MAGIC   0x53504831U /* "SPH1" */
#define SPORTS_HIST_VERSION 1U

struct sports_hist_file {
	uint32_t                    magic;
	uint16_t                    version;
	uint16_t                    count;
	uint32_t                    crc32;
	uint32_t                    reserved;
	struct sports_history_entry entries[SPORTS_HISTORY_MAX];
};

/* Static scratch protected by `flog_mutex` to keep caller stacks shallow */
static struct sports_hist_file sp_hist_file;

static uint32_t sports_hist_file_crc(const struct sports_hist_file *f)
{
	uint32_t crc = 0U;

	crc = hssf__crc32_update(crc, &f->magic, sizeof(f->magic));
	crc = hssf__crc32_update(crc, &f->version, sizeof(f->version));
	crc = hssf__crc32_update(crc, &f->count, sizeof(f->count));
	crc = hssf__crc32_update(crc, f->entries, sizeof(f->entries));
	return crc;
}

size_t flash_log_load_sports_history(struct sports_history_entry *out, size_t max_entries)
{
	if (!flog_ready || out == NULL || max_entries == 0U) {
		return 0U;
	}

	size_t loaded = 0U;

	ext_flash_burst_begin();
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);

	struct fs_file_t f;

	fs_file_t_init(&f);
	if (fs_open(&f, SPORTS_HIST_PATH, FS_O_READ) == 0) {
		ssize_t n = fs_read(&f, &sp_hist_file, sizeof(sp_hist_file));

		(void)fs_close(&f);
		if (n == (ssize_t)sizeof(sp_hist_file) &&
		    sp_hist_file.magic == SPORTS_HIST_MAGIC &&
		    sp_hist_file.version == SPORTS_HIST_VERSION &&
		    sp_hist_file.count <= SPORTS_HISTORY_MAX &&
		    sp_hist_file.crc32 == sports_hist_file_crc(&sp_hist_file)) {
			loaded = (sp_hist_file.count < max_entries)
					 ? (size_t)sp_hist_file.count
					 : max_entries;
			if (loaded > 0U) {
				memcpy(out, sp_hist_file.entries, loaded * sizeof(out[0]));
			}
		} else {
			printk("[FLOG] Ignoring invalid/stale %s (n=%d)\n",
			       SPORTS_HIST_PATH, (int)n);
		}
	}

	(void)k_mutex_unlock(&flog_mutex);
	ext_flash_burst_end();

	if (loaded > 0U) {
		printk("[FLOG] Loaded %u recent sports session(s) from %s\n",
		       (unsigned int)loaded, SPORTS_HIST_PATH);
	}
	return loaded;
}

int flash_log_save_sports_history(const struct sports_history_entry *entries, size_t count)
{
	if (!flog_ready) {
		return -ENODEV;
	}
	if (count > 0U && entries == NULL) {
		return -EINVAL;
	}

	size_t take = (count <= SPORTS_HISTORY_MAX) ? count : SPORTS_HISTORY_MAX;

	ext_flash_burst_begin();
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);

	memset(&sp_hist_file, 0, sizeof(sp_hist_file));
	sp_hist_file.magic = SPORTS_HIST_MAGIC;
	sp_hist_file.version = SPORTS_HIST_VERSION;
	sp_hist_file.count = (uint16_t)take;
	if (take > 0U) {
		memcpy(sp_hist_file.entries, entries, take * sizeof(entries[0]));
	}
	sp_hist_file.crc32 = sports_hist_file_crc(&sp_hist_file);

	(void)fs_unlink(SPORTS_HIST_TMP);

	struct fs_file_t f;

	fs_file_t_init(&f);
	int rc = fs_open(&f, SPORTS_HIST_TMP, FS_O_CREATE | FS_O_WRITE);

	if (rc == 0) {
		ssize_t wr = fs_write(&f, &sp_hist_file, sizeof(sp_hist_file));
		int cl = fs_close(&f);

		if (wr != (ssize_t)sizeof(sp_hist_file) || cl < 0) {
			(void)fs_unlink(SPORTS_HIST_TMP);
			rc = -EIO;
		} else {
			rc = fs_rename(SPORTS_HIST_TMP, SPORTS_HIST_PATH);
			if (rc < 0) {
				(void)fs_unlink(SPORTS_HIST_TMP);
			}
		}
	}

	(void)k_mutex_unlock(&flog_mutex);
	ext_flash_burst_end();

	if (rc < 0) {
		printk("[FLOG][ERR] Failed to save %s (%d)\n", SPORTS_HIST_PATH, rc);
	}
	return rc;
}

/* =========================================================================
 * Cached Night Sleep Moon Phase 1-bpp Bitmap (`/lfs/moon.bin`)
 * ========================================================================= */
#define MOON_CACHE_PATH    LFS_MOUNT_POINT "/moon.bin"
#define MOON_CACHE_TMP     LFS_MOUNT_POINT "/moon.tmp"
#define MOON_CACHE_MAGIC   0x4D4F4E31U /* "MON1" */
#define MOON_CACHE_VERSION 1U
#define MOON_BITMAP_MAX_B  2592U       /* 144x144 @ 1 bpp */

struct moon_cache_file {
	uint32_t magic;
	uint16_t version;
	uint16_t bitmap_len;
	uint32_t yyyymmdd;
	uint32_t crc32;
	uint8_t  bitmap[MOON_BITMAP_MAX_B];
};

static struct moon_cache_file moon_file_scratch;

static uint32_t moon_cache_file_crc(const struct moon_cache_file *f)
{
	uint32_t crc = 0U;

	crc = hssf__crc32_update(crc, &f->magic, sizeof(f->magic));
	crc = hssf__crc32_update(crc, &f->version, sizeof(f->version));
	crc = hssf__crc32_update(crc, &f->bitmap_len, sizeof(f->bitmap_len));
	crc = hssf__crc32_update(crc, &f->yyyymmdd, sizeof(f->yyyymmdd));
	crc = hssf__crc32_update(crc, f->bitmap, sizeof(f->bitmap));
	return crc;
}

bool flash_log_load_moon_bitmap(uint8_t *bitmap_out, size_t bitmap_len, uint32_t *yyyymmdd_out)
{
	if (!flog_ready || bitmap_out == NULL || bitmap_len != MOON_BITMAP_MAX_B) {
		return false;
	}

	bool loaded = false;

	ext_flash_burst_begin();
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);

	struct fs_file_t f;

	fs_file_t_init(&f);
	if (fs_open(&f, MOON_CACHE_PATH, FS_O_READ) == 0) {
		ssize_t n = fs_read(&f, &moon_file_scratch, sizeof(moon_file_scratch));

		(void)fs_close(&f);
		if (n == (ssize_t)sizeof(moon_file_scratch) &&
		    moon_file_scratch.magic == MOON_CACHE_MAGIC &&
		    moon_file_scratch.version == MOON_CACHE_VERSION &&
		    moon_file_scratch.bitmap_len == MOON_BITMAP_MAX_B &&
		    moon_file_scratch.crc32 == moon_cache_file_crc(&moon_file_scratch)) {
			memcpy(bitmap_out, moon_file_scratch.bitmap, MOON_BITMAP_MAX_B);
			if (yyyymmdd_out != NULL) {
				*yyyymmdd_out = moon_file_scratch.yyyymmdd;
			}
			loaded = true;
		} else {
			printk("[FLOG] Ignoring invalid/stale %s (n=%d)\n",
			       MOON_CACHE_PATH, (int)n);
		}
	}

	(void)k_mutex_unlock(&flog_mutex);
	ext_flash_burst_end();

	if (loaded) {
		printk("[FLOG] Loaded cached moon bitmap from %s (date=%u)\n",
		       MOON_CACHE_PATH, (unsigned int)(yyyymmdd_out ? *yyyymmdd_out : 0U));
	}
	return loaded;
}

int flash_log_save_moon_bitmap(const uint8_t *bitmap, size_t bitmap_len, uint32_t yyyymmdd)
{
	if (!flog_ready) {
		return -ENODEV;
	}
	if (bitmap == NULL || bitmap_len != MOON_BITMAP_MAX_B) {
		return -EINVAL;
	}

	ext_flash_burst_begin();
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);

	memset(&moon_file_scratch, 0, sizeof(moon_file_scratch));
	moon_file_scratch.magic = MOON_CACHE_MAGIC;
	moon_file_scratch.version = MOON_CACHE_VERSION;
	moon_file_scratch.bitmap_len = (uint16_t)MOON_BITMAP_MAX_B;
	moon_file_scratch.yyyymmdd = yyyymmdd;
	memcpy(moon_file_scratch.bitmap, bitmap, MOON_BITMAP_MAX_B);
	moon_file_scratch.crc32 = moon_cache_file_crc(&moon_file_scratch);

	(void)fs_unlink(MOON_CACHE_TMP);

	struct fs_file_t f;

	fs_file_t_init(&f);
	int rc = fs_open(&f, MOON_CACHE_TMP, FS_O_CREATE | FS_O_WRITE);

	if (rc == 0) {
		ssize_t wr = fs_write(&f, &moon_file_scratch, sizeof(moon_file_scratch));
		int cl = fs_close(&f);

		if (wr != (ssize_t)sizeof(moon_file_scratch) || cl < 0) {
			(void)fs_unlink(MOON_CACHE_TMP);
			rc = -EIO;
		} else {
			rc = fs_rename(MOON_CACHE_TMP, MOON_CACHE_PATH);
			if (rc < 0) {
				(void)fs_unlink(MOON_CACHE_TMP);
			}
		}
	}

	(void)k_mutex_unlock(&flog_mutex);
	ext_flash_burst_end();

	if (rc < 0) {
		printk("[FLOG][ERR] Failed to save %s (%d)\n", MOON_CACHE_PATH, rc);
	} else {
		printk("[FLOG] Saved cached moon bitmap to %s (date=%u)\n",
		       MOON_CACHE_PATH, (unsigned int)yyyymmdd);
	}
	return rc;
}

/* =========================================================================
 * BLE Binary Segment Sync Cursor & Sequential Block-Cached Reader
 * ========================================================================= */
size_t flash_log_plan_sync(uint16_t from_boot_id, uint16_t from_file_seq,
			   uint32_t from_offset, uint32_t *start_offset_out,
			   uint16_t *segs_to_send_out, uint32_t *total_bytes_out)
{
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	(void)flush_active_locked(false);

	size_t start_idx = seg_count;
	uint32_t start_off = 0U;

	if (!flog_ready || seg_count == 0U) {
		if (start_offset_out != NULL) {
			*start_offset_out = 0U;
		}
		if (segs_to_send_out != NULL) {
			*segs_to_send_out = 0U;
		}
		if (total_bytes_out != NULL) {
			*total_bytes_out = 0U;
		}
		(void)k_mutex_unlock(&flog_mutex);
		return 0U;
	}

	if (from_boot_id == 0U && from_file_seq == 0U && from_offset == 0U) {
		start_idx = 0U;
		start_off = 0U;
	} else {
		for (size_t i = 0U; i < seg_count; i++) {
			int cmp = seg_key_cmp(segs[i].boot_id, segs[i].file_seq,
					      from_boot_id, from_file_seq);

			if (cmp == 0) {
				if (from_offset < segs[i].size) {
					start_idx = i;
					start_off = from_offset;
				} else if (from_offset == segs[i].size) {
					start_idx = i + 1U;
					start_off = 0U;
				} else {
					/* Phone offset > watch segment size -> resync segment */
					start_idx = i;
					start_off = 0U;
				}
				break;
			}
			if (cmp > 0) {
				start_idx = i;
				start_off = 0U;
				break;
			}
		}
	}

	uint16_t n_segs = 0U;
	uint64_t tot_bytes = 0ULL;

	for (size_t i = start_idx; i < seg_count; i++) {
		uint32_t off = (i == start_idx) ? start_off : 0U;

		if (segs[i].size > off) {
			n_segs++;
			tot_bytes += (uint64_t)(segs[i].size - off);
		}
	}

	if (start_offset_out != NULL) {
		*start_offset_out = start_off;
	}
	if (segs_to_send_out != NULL) {
		*segs_to_send_out = n_segs;
	}
	if (total_bytes_out != NULL) {
		*total_bytes_out = (tot_bytes > UINT32_MAX) ? UINT32_MAX : (uint32_t)tot_bytes;
	}
	(void)k_mutex_unlock(&flog_mutex);
	return start_idx;
}

bool flash_log_get_segment_at(size_t seg_idx, struct flash_log_seg_info *out)
{
	bool ok = false;

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	if (flog_ready && seg_idx < seg_count && out != NULL) {
		*out = segs[seg_idx];
		ok = true;
	}
	(void)k_mutex_unlock(&flog_mutex);
	return ok;
}

int flash_log_read_chunk(uint16_t boot_id, uint16_t file_seq,
			 uint32_t offset, uint8_t *out, size_t max_len)
{
	if (!flog_ready || out == NULL || max_len == 0U) {
		return -EINVAL;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);

	if (read_cache_boot != boot_id ||
	    read_cache_seq != file_seq ||
	    read_cache_len == 0U ||
	    offset < read_cache_base_off ||
	    offset >= (read_cache_base_off + read_cache_len)) {
		char path[36];

		format_hssf_path(boot_id, file_seq, path, sizeof(path));
		struct fs_file_t f;

		fs_file_t_init(&f);
		if (fs_open(&f, path, FS_O_READ) != 0) {
			invalidate_read_cache_locked();
			(void)k_mutex_unlock(&flog_mutex);
			return -ENOENT;
		}
		if (fs_seek(&f, (off_t)offset, FS_SEEK_SET) != 0) {
			(void)fs_close(&f);
			invalidate_read_cache_locked();
			(void)k_mutex_unlock(&flog_mutex);
			return 0;
		}
		ssize_t n = fs_read(&f, read_cache_buf, READ_CACHE_BYTES);

		(void)fs_close(&f);
		if (n <= 0) {
			invalidate_read_cache_locked();
			(void)k_mutex_unlock(&flog_mutex);
			return 0;
		}
		read_cache_boot = boot_id;
		read_cache_seq = file_seq;
		read_cache_base_off = offset;
		read_cache_len = (uint16_t)n;
	}

	uint32_t rel = offset - read_cache_base_off;
	size_t avail = (size_t)(read_cache_len - rel);
	size_t take = (max_len < avail) ? max_len : avail;

	memcpy(out, &read_cache_buf[rel], take);
	(void)k_mutex_unlock(&flog_mutex);
	return (int)take;
}

/* =========================================================================
 * RTT Developer Console Commands (`ls`, `tail`, `logsteps`)
 * ========================================================================= */
void flash_log_rtt_list_files(void)
{
	if (!flog_ready) {
		printk("[FLOG] LittleFS not mounted.\n");
		return;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	printk("\n--- %s HSSF segments (%u files, %u B total, ram_buf=%u B) ---\n",
	       LFS_MOUNT_POINT, (unsigned int)seg_count,
	       (unsigned int)cached_total_log_bytes,
	       active_writer_open ? (unsigned int)active_writer.buf_used : 0U);
	for (size_t i = 0U; i < seg_count; i++) {
		printk("  b%05u_%03u.hssf   %u B\n",
		       (unsigned int)segs[i].boot_id,
		       (unsigned int)segs[i].file_seq,
		       (unsigned int)segs[i].size);
	}
	if (seg_count == 0U) {
		printk("  (no segments yet)\n");
	}
	(void)k_mutex_unlock(&flog_mutex);
}

static void print_decoded_hssf_record(uint16_t boot_id, const struct hssf_record *rec)
{
	long long utc_s = rec->has_utc ? (long long)(rec->utc_ts / 1000LL) : 0LL;

	if (rec->id == HSSF_REC_TIME_SYNC && rec->len >= sizeof(struct hssf_time_sync)) {
		struct hssf_time_sync ts;
		char src[17] = { 0 };

		memcpy(&ts, rec->payload, sizeof(ts));
		memcpy(src, ts.src, 16);
		printk("  [b#%u ts=%lldms utc=%llds] TIME_SYNC src=%s\n",
		       (unsigned int)boot_id, (long long)rec->ts,
		       (long long)(ts.unix_utc / 1000LL), src);
	} else if (rec->id == HSSF_REC_SHT41 && rec->len >= sizeof(struct hssf_rec_sht41)) {
		struct hssf_rec_sht41 e;

		memcpy(&e, rec->payload, sizeof(e));
		int ta = (e.temp_c_x100 < 0) ? -e.temp_c_x100 : e.temp_c_x100;

		printk("  [b#%u ts=%lldms utc=%llds] SHT41 %s%d.%02d C, %u.%02u %%RH\n",
		       (unsigned int)boot_id, (long long)rec->ts, utc_s,
		       (e.temp_c_x100 < 0) ? "-" : "", ta / 100, ta % 100,
		       (unsigned int)(e.rh_pct_x100 / 100U),
		       (unsigned int)(e.rh_pct_x100 % 100U));
	} else if (rec->id == HSSF_REC_BMI270_STEPS &&
		   rec->len >= sizeof(struct hssf_rec_bmi270_steps)) {
		struct hssf_rec_bmi270_steps s;

		memcpy(&s, rec->payload, sizeof(s));
		printk("  [b#%u ts=%lldms utc=%llds] STEPS +%u (%s, %us)\n",
		       (unsigned int)boot_id, (long long)rec->ts, utc_s,
		       (unsigned int)s.steps, activity_name(s.activity),
		       (unsigned int)s.dur_s);
	} else if (rec->id == HSSF_REC_NPM1300_POWER &&
		   rec->len >= sizeof(struct hssf_rec_npm1300_power)) {
		struct hssf_rec_npm1300_power p;

		memcpy(&p, rec->payload, sizeof(p));
		printk("  [b#%u ts=%lldms utc=%llds] POWER %u%% (%u mV, usb=%u)\n",
		       (unsigned int)boot_id, (long long)rec->ts, utc_s,
		       (unsigned int)p.soc_pct, (unsigned int)p.vbat_mv,
		       (unsigned int)p.usb_present);
	} else if (rec->id == HSSF_REC_SPORTS_EVENT &&
		   rec->len >= sizeof(struct hssf_rec_sports_event)) {
		struct hssf_rec_sports_event ev;
		char ev_str[9] = { 0 };

		memcpy(&ev, rec->payload, sizeof(ev));
		memcpy(ev_str, ev.event, 8);
		printk("  [b#%u ts=%lldms utc=%llds] SPORTS_EVT #%u %s\n",
		       (unsigned int)boot_id, (long long)rec->ts, utc_s,
		       (unsigned int)ev.session_id, ev_str);
	} else if (rec->id == HSSF_REC_SPORTS_HR &&
		   rec->len >= sizeof(struct hssf_rec_sports_hr)) {
		struct hssf_rec_sports_hr hr;

		memcpy(&hr, rec->payload, sizeof(hr));
		printk("  [b#%u ts=%lldms utc=%llds] SPORTS_HR #%u avg=%u (%u..%u, n=%u)\n",
		       (unsigned int)boot_id, (long long)rec->ts, utc_s,
		       (unsigned int)hr.session_id,
		       (unsigned int)hr.avg_bpm, (unsigned int)hr.min_bpm,
		       (unsigned int)hr.max_bpm, (unsigned int)hr.samples);
	} else if (rec->id == HSSF_REC_SUMMARY && rec->len >= sizeof(struct hssf_summary)) {
		struct hssf_summary sum;
		char rsn[9] = { 0 };

		memcpy(&sum, rec->payload, sizeof(sum));
		memcpy(rsn, sum.close_reason, 8);
		printk("  [b#%u ts=%lldms] SUMMARY recs=%u reason=%s\n",
		       (unsigned int)boot_id, (long long)rec->ts,
		       (unsigned int)sum.record_count, rsn);
	}
}

void flash_log_rtt_tail(uint8_t max_records)
{
	if (!flog_ready) {
		printk("[FLOG] LittleFS not mounted.\n");
		return;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	(void)flush_active_locked(false);
	invalidate_read_cache_locked();

	if (seg_count == 0U) {
		printk("[FLOG] No HSSF segments yet.\n");
		(void)k_mutex_unlock(&flog_mutex);
		return;
	}

	struct flash_log_seg_info target = segs[seg_count - 1U];
	char path[36];

	format_hssf_path(target.boot_id, target.file_seq, path, sizeof(path));
	struct lfs_buffered_reader br = { 0 };

	fs_file_t_init(&br.file);
	if (fs_open(&br.file, path, FS_O_READ) == 0) {
		struct hssf_reader r;
		uint8_t rec_buf[64];

		if (hssf_reader_open(&r, lfs_buffered_read_cb, &br,
				     target.size, io_scratch, sizeof(io_scratch)) == HSSF_OK) {
			/* Prime UTC offset from initial time_sync at data_offset if present */
			struct hssf_record first_rec;

			(void)hssf_reader_next(&r, &first_rec, rec_buf, sizeof(rec_buf));
			(void)hssf_reader_seek_tail(&r, 1536U, io_scratch, sizeof(io_scratch));

			printk("\n--- tail %s (%u B) ---\n", path, (unsigned int)target.size);
			struct hssf_record rec;
			uint32_t shown = 0U;

			while (hssf_reader_next(&r, &rec, rec_buf, sizeof(rec_buf)) == HSSF_OK) {
				if (rec.id != HSSF_REC_CRC_CHECKPOINT) {
					print_decoded_hssf_record(target.boot_id, &rec);
					if (++shown >= (uint32_t)max_records * 3U) {
						break;
					}
				}
			}
		}
		(void)fs_close(&br.file);
	}
	invalidate_read_cache_locked();
	(void)k_mutex_unlock(&flog_mutex);
}

void flash_log_rtt_dump_steps(void)
{
	if (!flog_ready) {
		printk("[FLOG] LittleFS not mounted.\n");
		return;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	(void)flush_active_locked(false);
	invalidate_read_cache_locked();

	size_t start_seg = (seg_count > 8U) ? (seg_count - 8U) : 0U;
	uint32_t printed = 0U;
	uint8_t rec_buf[64];

	printk("\n--- HSSF recent steps & time_sync summary ---\n");
	for (size_t i = start_seg; i < seg_count; i++) {
		char path[36];

		format_hssf_path(segs[i].boot_id, segs[i].file_seq, path, sizeof(path));
		struct lfs_buffered_reader br = { 0 };

		fs_file_t_init(&br.file);
		if (fs_open(&br.file, path, FS_O_READ) != 0) {
			continue;
		}
		struct hssf_reader r;

		if (hssf_reader_open(&r, lfs_buffered_read_cb, &br,
				     segs[i].size, io_scratch, sizeof(io_scratch)) == HSSF_OK) {
			struct hssf_record rec;

			while (hssf_reader_next(&r, &rec, rec_buf, sizeof(rec_buf)) == HSSF_OK) {
				bool show = (rec.id == HSSF_REC_TIME_SYNC ||
					     rec.id == HSSF_REC_SUMMARY);

				if (rec.id == HSSF_REC_BMI270_STEPS &&
				    rec.len >= sizeof(struct hssf_rec_bmi270_steps)) {
					struct hssf_rec_bmi270_steps st;

					memcpy(&st, rec.payload, sizeof(st));
					show = (st.steps > 0U);
				}
				if (show) {
					print_decoded_hssf_record(segs[i].boot_id, &rec);
					if ((++printed % 8U) == 0U) {
						k_msleep(8);
					}
				}
			}
		}
		(void)fs_close(&br.file);
	}

	invalidate_read_cache_locked();
	(void)k_mutex_unlock(&flog_mutex);
	printk("--- End of HSSF summary (%u records) ---\n\n", (unsigned int)printed);
}
