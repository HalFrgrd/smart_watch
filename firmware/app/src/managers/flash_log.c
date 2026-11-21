/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * 16 MB External NOR Flash Circular Sensor Logger (U6 Winbond W25Q512JVEIQ)
 *
 * - Unified 32-byte page-aligned records (8/page, 128/sector, 524,288 records ~1.0 yr)
 * - 16-record (512 B = 2 exact NOR pages) SRAM buffer; auto-flushes every 16 min
 *   and immediately on POWER OFF, REBOOT, or BLE Sync start
 * - O(log N) boot scan across 4,096 sectors (< 2 ms) + O(1) read by seq_id
 * - Auto-DPD (~1 uA idle) handled transparently by Zephyr PM Device Runtime on ext-flash0
 */

#include "managers/flash_log.h"
#include "managers/time_mgr.h"

#include <math.h>
#include <stddef.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

BUILD_ASSERT(sizeof(struct flash_log_rec) == FLASH_LOG_REC_SIZE,
	     "flash_log_rec must be exactly 32 bytes");

#define BOOT_ID_SETTINGS_KEY "sw/boot_id"
#define RAM_BUF_CAP          16U /* 512 B = 2 exact 256-byte NOR pages */
#define NOR_PAGE_RECS        8U  /* 256 B / 32 B */

static const struct device *const ext_flash = DEVICE_DT_GET(DT_ALIAS(ext_flash0));

static K_MUTEX_DEFINE(flog_mutex);
static bool flog_ready;
static uint16_t cur_boot_id = 1U;

/* Circular buffer state in flash */
static uint32_t flash_head_slot; /* Next 32-byte slot index to write [0..CAPACITY-1] */
static uint32_t flash_next_seq;  /* Next seq_id to be written to flash */
static uint32_t flash_tail_seq;  /* Oldest valid seq_id still retained */

/* 16-record (512 B) SRAM write-coalescing buffer */
static struct flash_log_rec ram_buf[RAM_BUF_CAP];
static uint16_t ram_count;

static uint16_t crc16_ccitt(const uint8_t *data, size_t len)
{
	uint16_t crc = 0xFFFFU;

	for (size_t i = 0U; i < len; i++) {
		crc ^= (uint16_t)data[i] << 8;
		for (int b = 0; b < 8; b++) {
			if ((crc & 0x8000U) != 0U) {
				crc = (uint16_t)((crc << 1) ^ 0x1021U);
			} else {
				crc <<= 1;
			}
		}
	}
	return crc;
}

static bool rec_is_valid(const struct flash_log_rec *rec)
{
	if (rec->schema_ver != FLASH_LOG_SCHEMA_SENSOR_1MIN &&
	    rec->schema_ver != FLASH_LOG_SCHEMA_TIME_ANCHOR &&
	    rec->schema_ver != FLASH_LOG_SCHEMA_DESC) {
		return false;
	}
	uint16_t calc = crc16_ccitt((const uint8_t *)rec,
				    offsetof(struct flash_log_rec, crc16));

	return (calc == rec->crc16);
}

static int read_slot_locked(uint32_t slot, struct flash_log_rec *out)
{
	if (slot >= FLASH_LOG_CAPACITY_RECS) {
		return -EINVAL;
	}
	off_t addr = (off_t)(FLASH_PART_LOG_OFFSET + slot * FLASH_LOG_REC_SIZE);

	return flash_read(ext_flash, addr, out, sizeof(*out));
}

static bool read_sector_first_locked(uint32_t sect, struct flash_log_rec *out)
{
	if (read_slot_locked(sect * FLASH_LOG_RECS_PER_SECT, out) != 0) {
		return false;
	}
	return rec_is_valid(out);
}

static uint32_t find_last_valid_in_sector_locked(uint32_t sect, struct flash_log_rec *last_out)
{
	uint32_t lo = 0U;
	uint32_t hi = FLASH_LOG_RECS_PER_SECT - 1U;
	uint32_t best = 0U;
	struct flash_log_rec tmp;

	(void)read_slot_locked(sect * FLASH_LOG_RECS_PER_SECT, last_out);

	while (lo <= hi) {
		uint32_t mid = lo + (hi - lo) / 2U;

		if (read_slot_locked(sect * FLASH_LOG_RECS_PER_SECT + mid, &tmp) == 0 &&
		    rec_is_valid(&tmp) && tmp.seq_id >= last_out->seq_id) {
			best = mid;
			*last_out = tmp;
			lo = mid + 1U;
		} else {
			if (mid == 0U) {
				break;
			}
			hi = mid - 1U;
		}
	}
	return best;
}

static void scan_ring_buffer_locked(void)
{
	struct flash_log_rec s0, slast, head_rec, tail_rec;

	flash_head_slot = 0U;
	flash_next_seq = 0U;
	flash_tail_seq = 0U;

	if (!read_sector_first_locked(0U, &s0)) {
		/* Empty / virgin 16 MB log partition */
		return;
	}

	uint32_t head_sect = 0U;
	bool wrapped = false;

	if (read_sector_first_locked(FLASH_LOG_NUM_SECTORS - 1U, &slast)) {
		if (slast.seq_id > s0.seq_id) {
			/* Reached final sector without wrapping into sector 0 yet */
			head_sect = FLASH_LOG_NUM_SECTORS - 1U;
		} else {
			/* Wrapped: binary-search monotonic seq_id cliff from sector 0 */
			wrapped = true;
			uint32_t lo = 0U;
			uint32_t hi = FLASH_LOG_NUM_SECTORS - 1U;

			while (lo <= hi) {
				uint32_t mid = lo + (hi - lo) / 2U;
				struct flash_log_rec sm;

				if (read_sector_first_locked(mid, &sm) && sm.seq_id >= s0.seq_id) {
					head_sect = mid;
					lo = mid + 1U;
				} else {
					if (mid == 0U) {
						break;
					}
					hi = mid - 1U;
				}
			}
		}
	} else {
		/* Not wrapped: binary-search highest valid sector in [0 .. NUM_SECTORS-1] */
		uint32_t lo = 0U;
		uint32_t hi = FLASH_LOG_NUM_SECTORS - 1U;

		while (lo <= hi) {
			uint32_t mid = lo + (hi - lo) / 2U;
			struct flash_log_rec sm;

			if (read_sector_first_locked(mid, &sm) && sm.seq_id >= s0.seq_id) {
				head_sect = mid;
				lo = mid + 1U;
			} else {
				if (mid == 0U) {
					break;
				}
				hi = mid - 1U;
			}
		}
	}

	uint32_t last_in_sect = find_last_valid_in_sector_locked(head_sect, &head_rec);

	flash_head_slot = (head_sect * FLASH_LOG_RECS_PER_SECT + last_in_sect + 1U) %
			  FLASH_LOG_CAPACITY_RECS;
	flash_next_seq = head_rec.seq_id + 1U;

	if (wrapped) {
		uint32_t tail_sect = (head_sect + 1U) % FLASH_LOG_NUM_SECTORS;

		if (read_sector_first_locked(tail_sect, &tail_rec)) {
			flash_tail_seq = tail_rec.seq_id;
		} else {
			uint32_t next_tail = (head_sect + 2U) % FLASH_LOG_NUM_SECTORS;

			flash_tail_seq = read_sector_first_locked(next_tail, &tail_rec)
						 ? tail_rec.seq_id
						 : s0.seq_id;
		}
	} else {
		flash_tail_seq = s0.seq_id;
	}
}

static int flush_ram_buffer_locked(void)
{
	if (!flog_ready || ram_count == 0U) {
		return 0;
	}

	uint16_t idx = 0U;

	while (idx < ram_count) {
		/* Erase 4 KB sector cleanly whenever entering a new sector boundary */
		if ((flash_head_slot % FLASH_LOG_RECS_PER_SECT) == 0U) {
			uint32_t sect = flash_head_slot / FLASH_LOG_RECS_PER_SECT;
			off_t sect_addr = (off_t)(FLASH_PART_LOG_OFFSET +
						  sect * FLASH_LOG_SECTOR_SIZE);
			struct flash_log_rec old_first;
			bool overwriting = read_sector_first_locked(sect, &old_first);

			int er = flash_erase(ext_flash, sect_addr, FLASH_LOG_SECTOR_SIZE);

			if (er != 0) {
				printk("[FLOG][ERR] erase sector %u failed (%d)\n", sect, er);
				return er;
			}
			if (overwriting) {
				uint32_t next_sect = (sect + 1U) % FLASH_LOG_NUM_SECTORS;
				struct flash_log_rec next_first;

				if (read_sector_first_locked(next_sect, &next_first)) {
					flash_tail_seq = next_first.seq_id;
				}
			}
		}

		/* Write up to the end of the current 256-byte NOR page (max 8 records) */
		uint32_t in_page = flash_head_slot % NOR_PAGE_RECS;
		uint32_t page_room = NOR_PAGE_RECS - in_page;
		uint32_t rem = (uint32_t)(ram_count - idx);
		uint32_t take = (rem < page_room) ? rem : page_room;

		off_t wr_addr = (off_t)(FLASH_PART_LOG_OFFSET +
					flash_head_slot * FLASH_LOG_REC_SIZE);
		int wr = flash_write(ext_flash, wr_addr, &ram_buf[idx],
				     take * FLASH_LOG_REC_SIZE);

		if (wr != 0) {
			printk("[FLOG][ERR] write @ 0x%06x failed (%d)\n",
			       (unsigned int)wr_addr, wr);
			return wr;
		}

		flash_head_slot = (flash_head_slot + take) % FLASH_LOG_CAPACITY_RECS;
		flash_next_seq += take;
		idx = (uint16_t)(idx + take);
	}

	ram_count = 0U;
	return 0;
}

static int push_record_locked(struct flash_log_rec *rec)
{
	rec->boot_id = cur_boot_id;
	rec->seq_id = flash_next_seq + (uint32_t)ram_count;
	rec->uptime_s = (uint32_t)(k_uptime_get() / 1000LL);
	rec->crc16 = crc16_ccitt((const uint8_t *)rec,
				 offsetof(struct flash_log_rec, crc16));

	ram_buf[ram_count++] = *rec;
	if (ram_count >= RAM_BUF_CAP) {
		return flush_ram_buffer_locked();
	}
	return 0;
}

static void emit_schema_desc_locked(uint8_t target_schema, const char *desc_str)
{
	size_t len = strlen(desc_str);
	uint8_t chunk = 0U;

	for (size_t off = 0U; off < len; off += 12U) {
		struct flash_log_rec rec;
		size_t take = ((len - off) > 12U) ? 12U : (len - off);
		bool is_last = ((off + take) >= len);

		memset(&rec, 0, sizeof(rec));
		rec.schema_ver = FLASH_LOG_SCHEMA_DESC;
		rec.flags = 0U;
		rec.unix_ts = 0U;
		rec.payload.desc.target_schema = target_schema;
		rec.payload.desc.chunk_idx = chunk | (is_last ? FLASH_LOG_DESC_LAST_CHUNK : 0U);
		memcpy(rec.payload.desc.text, &desc_str[off], take);
		(void)push_record_locked(&rec);
		chunk++;
	}
}

int flash_log_init(void)
{
	/* Increment persistent power-cycle counter (`boot_id`) in internal ZMS */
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

	if (!device_is_ready(ext_flash)) {
		printk("[FLOG][ERR] ext-flash0 (W25Q512JV) not ready!\n");
		return -ENODEV;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	scan_ring_buffer_locked();
	flog_ready = true;

	/*
	 * Emit rich self-describing schema records (schema_ver=250) once per boot
	 * (~1 page per schema) so any raw flash dump is 100% self-documenting
	 * even without source code or after circular wrap-around.
	 */
	emit_schema_desc_locked(0U,
		"hdr=<BBHIII> ver,flags(t0:1,env2,usb3),boot,seq,up_s,unix; [16:30]=pay; [30:32]=crc16_ccitt");
	emit_schema_desc_locked(FLASH_LOG_SCHEMA_SENSOR_1MIN,
		"v1 SENSOR <hHHBBHB3x> temp_c*100,rh_pct*100,steps_delta,act(0S/1W/2R),soc_pct,vbat_mv,dur_s");
	emit_schema_desc_locked(FLASH_LOG_SCHEMA_TIME_ANCHOR,
		"v2 TIME_ANCHOR <I10x> prev_unix_s (new=hdr.unix, src=flags&3:0=UNSET/1=MAN/2=BLE)");

	uint32_t t_seq = flash_tail_seq;
	uint32_t h_seq = flash_next_seq + (uint32_t)ram_count;

	(void)k_mutex_unlock(&flog_mutex);

	printk("[FLOG] W25Q512JV ready | boot_id=%u | seq=[%u..%u) (%u recs)\n",
	       (unsigned int)cur_boot_id, t_seq, h_seq, h_seq - t_seq);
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

	struct flash_log_rec rec;

	memset(&rec, 0, sizeof(rec));
	rec.schema_ver = FLASH_LOG_SCHEMA_SENSOR_1MIN;
	rec.flags = ((uint8_t)tsrc & FLASH_LOG_FLAG_TIME_SRC_MASK) |
		    (env_valid ? FLASH_LOG_FLAG_ENV_VALID : 0U) |
		    (vbus_present ? FLASH_LOG_FLAG_VBUS_PRESENT : 0U);
	rec.unix_ts = unix_ts;
	rec.payload.sensor.temp_c_x100 = (int16_t)CLAMP((int32_t)lroundf(temp_c * 100.0f),
							-4000, 12500);
	rec.payload.sensor.rh_pct_x100 = (uint16_t)CLAMP((int32_t)lroundf(rh_pct * 100.0f),
							 0, 10000);
	rec.payload.sensor.steps_delta = steps_delta;
	rec.payload.sensor.activity = activity;
	rec.payload.sensor.soc_pct = (soc_pct > 100U) ? 100U : soc_pct;
	rec.payload.sensor.vbat_mv = vbat_mv;
	rec.payload.sensor.duration_s = duration_s;

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	int ret = push_record_locked(&rec);

	(void)k_mutex_unlock(&flog_mutex);
	return ret;
}

int flash_log_append_time_anchor(uint32_t new_unix_ts, uint32_t prev_unix_ts, uint8_t time_src)
{
	if (!flog_ready) {
		return -ENODEV;
	}

	struct flash_log_rec rec;

	memset(&rec, 0, sizeof(rec));
	rec.schema_ver = FLASH_LOG_SCHEMA_TIME_ANCHOR;
	rec.flags = (time_src & FLASH_LOG_FLAG_TIME_SRC_MASK);
	rec.unix_ts = new_unix_ts;
	rec.payload.anchor.prev_unix_ts = prev_unix_ts;

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	int ret = push_record_locked(&rec);

	(void)k_mutex_unlock(&flog_mutex);
	return ret;
}

int flash_log_flush(void)
{
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	int ret = flush_ram_buffer_locked();

	(void)k_mutex_unlock(&flog_mutex);
	return ret;
}

void flash_log_get_info(struct flash_log_info *out)
{
	if (out == NULL) {
		return;
	}
	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	out->ready = flog_ready;
	out->boot_id = cur_boot_id;
	out->tail_seq = flash_tail_seq;
	out->head_seq = flash_next_seq + (uint32_t)ram_count;
	out->buffered_count = ram_count;
	(void)k_mutex_unlock(&flog_mutex);
}

int flash_log_read_by_seq(uint32_t seq_id, struct flash_log_rec *out)
{
	if (out == NULL || !flog_ready) {
		return -EINVAL;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);
	uint32_t total_head = flash_next_seq + (uint32_t)ram_count;

	if (seq_id < flash_tail_seq || seq_id >= total_head) {
		(void)k_mutex_unlock(&flog_mutex);
		return -ENOENT;
	}

	if (seq_id >= flash_next_seq) {
		*out = ram_buf[seq_id - flash_next_seq];
		(void)k_mutex_unlock(&flog_mutex);
		return 0;
	}

	uint32_t dist = flash_next_seq - seq_id;

	if (dist > FLASH_LOG_CAPACITY_RECS) {
		(void)k_mutex_unlock(&flog_mutex);
		return -ENOENT;
	}

	uint32_t slot = (flash_head_slot + FLASH_LOG_CAPACITY_RECS - dist) %
			FLASH_LOG_CAPACITY_RECS;
	int ret = read_slot_locked(slot, out);

	(void)k_mutex_unlock(&flog_mutex);

	if (ret != 0) {
		return ret;
	}
	if (!rec_is_valid(out) || out->seq_id != seq_id) {
		return -EIO;
	}
	return 0;
}

size_t flash_log_load_recent_env(int16_t *temp_x10_out, uint8_t *rh_out, size_t max_samples)
{
	if (!flog_ready || temp_x10_out == NULL || rh_out == NULL || max_samples == 0U) {
		return 0U;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);

	uint32_t avail = flash_next_seq - flash_tail_seq;

	if (avail == 0U) {
		(void)k_mutex_unlock(&flog_mutex);
		return 0U;
	}

	/* Walk backward in 16-record (512 B) chunks to avoid 1,440 individual flash reads */
	size_t found = 0U;
	uint32_t back = 0U;
	uint32_t max_scan = (avail < (uint32_t)(max_samples + 128U))
				    ? avail
				    : (uint32_t)(max_samples + 128U);
	struct flash_log_rec chunk[16];

	while (back < max_scan && found < max_samples) {
		uint32_t take = ((max_scan - back) < 16U) ? (max_scan - back) : 16U;
		uint32_t end_slot = (flash_head_slot + FLASH_LOG_CAPACITY_RECS - back) %
				    FLASH_LOG_CAPACITY_RECS;

		if (end_slot == 0U) {
			end_slot = FLASH_LOG_CAPACITY_RECS;
		}
		if (take > end_slot) {
			take = end_slot;
		}
		uint32_t start_slot = end_slot - take;
		off_t addr = (off_t)(FLASH_PART_LOG_OFFSET + start_slot * FLASH_LOG_REC_SIZE);

		if (flash_read(ext_flash, addr, chunk, take * FLASH_LOG_REC_SIZE) != 0) {
			break;
		}

		for (int i = (int)take - 1; i >= 0 && found < max_samples; i--) {
			if (rec_is_valid(&chunk[i]) &&
			    chunk[i].schema_ver == FLASH_LOG_SCHEMA_SENSOR_1MIN &&
			    (chunk[i].flags & FLASH_LOG_FLAG_ENV_VALID) != 0U) {
				temp_x10_out[found] = (int16_t)(chunk[i].payload.sensor.temp_c_x100 / 10);
				rh_out[found] = (uint8_t)CLAMP(
					(int)(chunk[i].payload.sensor.rh_pct_x100 / 100U), 0, 100);
				found++;
			}
		}
		back += take;
	}

	(void)k_mutex_unlock(&flog_mutex);

	/* Reverse in-place so output is chronological: oldest [0] .. newest [found-1] */
	for (size_t i = 0U; i < found / 2U; i++) {
		size_t j = found - 1U - i;
		int16_t tt = temp_x10_out[i];
		uint8_t tr = rh_out[i];

		temp_x10_out[i] = temp_x10_out[j];
		temp_x10_out[j] = tt;
		rh_out[i] = rh_out[j];
		rh_out[j] = tr;
	}

	return found;
}
