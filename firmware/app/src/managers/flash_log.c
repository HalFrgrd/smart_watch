/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * 16 MB External NOR Flash Variable-Length Circular Sensor Logger (U6 W25Q512JVEIQ)
 *
 * - Variable-length TLV frames: [0xA5, schema_ver, payload_len, flags, payload..., crc16]
 * - Every payload begins with (uint16_t boot_id, uint32_t seq_id) so O(log N) boot scan
 *   works uniformly across all current and future schemas of any size (up to 240 B)
 * - Records never cross a 4 KB erase sector boundary (clean wrap-around without slicing)
 * - 512 B SRAM write-coalescing buffer; auto-flushes when full and on POWER OFF / REBOOT
 * - Single-frame self-describing `schema_ver = 250` records emitted once per boot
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
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#define BOOT_ID_SETTINGS_KEY "sw/boot_id"
#define RAM_BUF_BYTES        512U

/* Common prefix inside every schema payload (for uniform O(log N) sector boot scan) */
struct __attribute__((packed)) payload_prefix {
	uint16_t boot_id;
	uint32_t seq_id;
};

static const struct device *const ext_flash = DEVICE_DT_GET(DT_ALIAS(ext_flash0));

static K_MUTEX_DEFINE(flog_mutex);
static bool flog_ready;
static uint16_t cur_boot_id = 1U;

/* Circular buffer head in flash (byte position within 16 MB partition) */
static uint32_t head_sector; /* 0 .. FLASH_LOG_NUM_SECTORS - 1 */
static uint16_t head_offset; /* 0 .. FLASH_LOG_SECTOR_SIZE */
static uint32_t next_seq;    /* Next monotonic seq_id to assign */

/* 512-byte SRAM write-coalescing buffer */
static uint8_t ram_buf[RAM_BUF_BYTES];
static uint16_t ram_used;

/* Scratch sector buffer used only during boot scan / 24H reload */
static uint8_t sect_scratch[FLASH_LOG_SECTOR_SIZE];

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

static bool parse_frame_from_buf(const uint8_t *buf, size_t avail,
				 struct flash_log_hdr *hdr_out,
				 uint32_t *seq_out, size_t *frame_len_out)
{
	if (avail < (FLASH_LOG_HDR_SIZE + sizeof(struct payload_prefix) + FLASH_LOG_CRC_SIZE)) {
		return false;
	}
	struct flash_log_hdr hdr;

	memcpy(&hdr, buf, sizeof(hdr));
	if (hdr.magic != FLASH_LOG_MAGIC ||
	    hdr.payload_len < sizeof(struct payload_prefix) ||
	    hdr.payload_len > FLASH_LOG_MAX_PAYLOAD) {
		return false;
	}

	size_t total = FLASH_LOG_HDR_SIZE + (size_t)hdr.payload_len + FLASH_LOG_CRC_SIZE;

	if (total > avail) {
		return false;
	}

	uint16_t crc_rx = sys_get_le16(&buf[FLASH_LOG_HDR_SIZE + hdr.payload_len]);
	uint16_t crc_calc = crc16_ccitt(buf, FLASH_LOG_HDR_SIZE + (size_t)hdr.payload_len);

	if (crc_rx != crc_calc) {
		return false;
	}

	if (hdr_out != NULL) {
		*hdr_out = hdr;
	}
	if (seq_out != NULL) {
		*seq_out = sys_get_le32(&buf[FLASH_LOG_HDR_SIZE + 2U]);
	}
	if (frame_len_out != NULL) {
		*frame_len_out = total;
	}
	return true;
}

static bool read_sector_first_seq_locked(uint32_t sect, uint32_t *seq_out)
{
	uint8_t tmp[FLASH_LOG_HDR_SIZE + FLASH_LOG_MAX_PAYLOAD + FLASH_LOG_CRC_SIZE];
	off_t addr = (off_t)(FLASH_PART_LOG_OFFSET + sect * FLASH_LOG_SECTOR_SIZE);

	/* Read first 4-byte header first so we only pull exact payload_len + crc */
	if (flash_read(ext_flash, addr, tmp, FLASH_LOG_HDR_SIZE) != 0) {
		return false;
	}
	if (tmp[0] != FLASH_LOG_MAGIC ||
	    tmp[2] < sizeof(struct payload_prefix) ||
	    tmp[2] > FLASH_LOG_MAX_PAYLOAD) {
		return false;
	}
	size_t rem = (size_t)tmp[2] + FLASH_LOG_CRC_SIZE;

	if (flash_read(ext_flash, addr + (off_t)FLASH_LOG_HDR_SIZE,
		       &tmp[FLASH_LOG_HDR_SIZE], rem) != 0) {
		return false;
	}
	return parse_frame_from_buf(tmp, FLASH_LOG_HDR_SIZE + rem, NULL, seq_out, NULL);
}

static void scan_ring_buffer_locked(void)
{
	uint32_t s0_seq = 0U;
	uint32_t slast_seq = 0U;

	head_sector = 0U;
	head_offset = 0U;
	next_seq = 0U;

	if (!read_sector_first_seq_locked(0U, &s0_seq)) {
		return; /* Virgin / empty 16 MB partition */
	}

	uint32_t newest_sect = 0U;

	if (read_sector_first_seq_locked(FLASH_LOG_NUM_SECTORS - 1U, &slast_seq) &&
	    slast_seq > s0_seq) {
		newest_sect = FLASH_LOG_NUM_SECTORS - 1U;
	} else {
		/* Works for both non-wrapped and wrapped ring buffers! */
		uint32_t lo = 0U;
		uint32_t hi = FLASH_LOG_NUM_SECTORS - 1U;

		while (lo <= hi) {
			uint32_t mid = lo + (hi - lo) / 2U;
			uint32_t sm_seq = 0U;

			if (read_sector_first_seq_locked(mid, &sm_seq) && sm_seq >= s0_seq) {
				newest_sect = mid;
				lo = mid + 1U;
			} else {
				if (mid == 0U) {
					break;
				}
				hi = mid - 1U;
			}
		}
	}

	/* Walk frames inside `newest_sect` (one 4 KB read) to find exact byte tail */
	off_t sect_addr = (off_t)(FLASH_PART_LOG_OFFSET + newest_sect * FLASH_LOG_SECTOR_SIZE);

	if (flash_read(ext_flash, sect_addr, sect_scratch, sizeof(sect_scratch)) != 0) {
		return;
	}

	size_t off = 0U;
	uint32_t last_seq = s0_seq;

	while (off < FLASH_LOG_SECTOR_SIZE) {
		uint32_t f_seq = 0U;
		size_t f_len = 0U;

		if (!parse_frame_from_buf(&sect_scratch[off], FLASH_LOG_SECTOR_SIZE - off,
					  NULL, &f_seq, &f_len)) {
			break;
		}
		last_seq = f_seq;
		off += f_len;
	}

	head_sector = newest_sect;
	head_offset = (uint16_t)off;
	next_seq = last_seq + 1U;
}

static int flush_ram_buffer_locked(void)
{
	if (!flog_ready || ram_used == 0U) {
		return 0;
	}

	uint16_t pos = 0U;

	while (pos < ram_used) {
		size_t f_len = 0U;

		if (!parse_frame_from_buf(&ram_buf[pos], (size_t)(ram_used - pos),
					  NULL, NULL, &f_len)) {
			break;
		}

		/* If frame won't fit in current 4 KB sector, advance cleanly to next sector */
		if ((size_t)head_offset + f_len > FLASH_LOG_SECTOR_SIZE) {
			head_sector = (head_sector + 1U) % FLASH_LOG_NUM_SECTORS;
			head_offset = 0U;
		}

		/* Erase 4 KB sector whenever starting at offset 0 */
		if (head_offset == 0U) {
			off_t sect_addr = (off_t)(FLASH_PART_LOG_OFFSET +
						  head_sector * FLASH_LOG_SECTOR_SIZE);
			int er = flash_erase(ext_flash, sect_addr, FLASH_LOG_SECTOR_SIZE);

			if (er != 0) {
				printk("[FLOG][ERR] erase sector %u failed (%d)\n",
				       head_sector, er);
				return er;
			}
		}

		/* Coalesce consecutive buffered frames that fit in the current sector */
		size_t batch_len = f_len;

		while ((pos + batch_len) < ram_used) {
			size_t next_len = 0U;

			if (!parse_frame_from_buf(&ram_buf[pos + batch_len],
						  (size_t)(ram_used - pos - batch_len),
						  NULL, NULL, &next_len)) {
				break;
			}
			if ((size_t)head_offset + batch_len + next_len > FLASH_LOG_SECTOR_SIZE) {
				break;
			}
			batch_len += next_len;
		}

		off_t wr_addr = (off_t)(FLASH_PART_LOG_OFFSET +
					head_sector * FLASH_LOG_SECTOR_SIZE + head_offset);
		int wr = flash_write(ext_flash, wr_addr, &ram_buf[pos], batch_len);

		if (wr != 0) {
			printk("[FLOG][ERR] write @ 0x%06x failed (%d)\n",
			       (unsigned int)wr_addr, wr);
			return wr;
		}

		head_offset = (uint16_t)(head_offset + batch_len);
		pos = (uint16_t)(pos + batch_len);
	}

	ram_used = 0U;
	return 0;
}

static int append_frame_locked(uint8_t schema_ver, uint8_t flags,
			       const void *payload, uint8_t payload_len)
{
	size_t total = FLASH_LOG_HDR_SIZE + (size_t)payload_len + FLASH_LOG_CRC_SIZE;

	if (payload_len > FLASH_LOG_MAX_PAYLOAD || total > RAM_BUF_BYTES) {
		return -EINVAL;
	}

	if ((size_t)ram_used + total > RAM_BUF_BYTES) {
		int err = flush_ram_buffer_locked();

		if (err != 0) {
			return err;
		}
	}

	uint8_t *dst = &ram_buf[ram_used];
	struct flash_log_hdr hdr = {
		.magic = FLASH_LOG_MAGIC,
		.schema_ver = schema_ver,
		.payload_len = payload_len,
		.flags = flags,
	};

	memcpy(dst, &hdr, sizeof(hdr));
	memcpy(&dst[FLASH_LOG_HDR_SIZE], payload, payload_len);
	uint16_t crc = crc16_ccitt(dst, FLASH_LOG_HDR_SIZE + (size_t)payload_len);

	sys_put_le16(crc, &dst[FLASH_LOG_HDR_SIZE + payload_len]);
	ram_used = (uint16_t)(ram_used + total);
	next_seq++;
	return 0;
}

static void emit_schema_desc_locked(uint8_t target_schema, const char *desc_text)
{
	size_t text_len = strlen(desc_text);
	/* Payload: [boot_id(2), seq_id(4), target_schema(1), ASCII text...] */
	size_t max_text = FLASH_LOG_MAX_PAYLOAD - 7U;

	if (text_len > max_text) {
		text_len = max_text;
	}

	uint8_t pay[FLASH_LOG_MAX_PAYLOAD];

	sys_put_le16(cur_boot_id, &pay[0]);
	sys_put_le32(next_seq, &pay[2]);
	pay[6] = target_schema;
	memcpy(&pay[7], desc_text, text_len);
	(void)append_frame_locked(FLASH_LOG_SCHEMA_DESC, 0U, pay, (uint8_t)(7U + text_len));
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
	 * Emit single-frame, human-readable self-describing schema records (schema_ver=250)
	 * once per boot (~110 B each — no chunking, uses only the exact bytes needed).
	 */
	emit_schema_desc_locked(0U,
		"FRAME: [0xA5,ver,len,flags(t_src0:1,env2,usb3)] + payload[len] + crc16_ccitt_le");
	emit_schema_desc_locked(FLASH_LOG_SCHEMA_SENSOR_1MIN,
		"v1 SENSOR (23B LE): u16 boot,u32 seq,u32 up_s,u32 unix_s(0=unset),i16 temp_c*100,"
		"u16 rh_pct*100,u16 steps_delta,u8 act(0=STILL,1=WALK,2=RUN),u8 soc_pct,u16 vbat_mv,u8 dur_s");
	emit_schema_desc_locked(FLASH_LOG_SCHEMA_TIME_ANCHOR,
		"v2 TIME_ANCHOR (18B LE): u16 boot,u32 seq,u32 up_s,u32 new_unix_s,u32 prev_unix_s "
		"(time_src=flags&3: 0=UNSET,1=MANUAL,2=BLE)");

	uint32_t h_sect = head_sector;
	uint16_t h_off = head_offset;
	uint32_t n_seq = next_seq;

	(void)k_mutex_unlock(&flog_mutex);

	printk("[FLOG] W25Q512JV ready | boot_id=%u | head=S%u+%u | next_seq=%u\n",
	       (unsigned int)cur_boot_id, h_sect, (unsigned int)h_off, n_seq);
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
	uint8_t flags = ((uint8_t)tsrc & FLASH_LOG_FLAG_TIME_SRC_MASK) |
			(env_valid ? FLASH_LOG_FLAG_ENV_VALID : 0U) |
			(vbus_present ? FLASH_LOG_FLAG_VBUS_PRESENT : 0U);

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);

	struct flash_log_sensor_v1 p = {
		.boot_id = cur_boot_id,
		.seq_id = next_seq,
		.uptime_s = (uint32_t)(k_uptime_get() / 1000LL),
		.unix_ts = unix_ts,
		.temp_c_x100 = (int16_t)CLAMP((int32_t)lroundf(temp_c * 100.0f), -4000, 12500),
		.rh_pct_x100 = (uint16_t)CLAMP((int32_t)lroundf(rh_pct * 100.0f), 0, 10000),
		.steps_delta = steps_delta,
		.activity = activity,
		.soc_pct = (soc_pct > 100U) ? 100U : soc_pct,
		.vbat_mv = vbat_mv,
		.duration_s = duration_s,
	};

	int ret = append_frame_locked(FLASH_LOG_SCHEMA_SENSOR_1MIN, flags, &p, sizeof(p));

	(void)k_mutex_unlock(&flog_mutex);
	return ret;
}

int flash_log_append_time_anchor(uint32_t new_unix_ts, uint32_t prev_unix_ts, uint8_t time_src)
{
	if (!flog_ready) {
		return -ENODEV;
	}

	uint8_t flags = (time_src & FLASH_LOG_FLAG_TIME_SRC_MASK);

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);

	struct flash_log_anchor_v2 p = {
		.boot_id = cur_boot_id,
		.seq_id = next_seq,
		.uptime_s = (uint32_t)(k_uptime_get() / 1000LL),
		.unix_ts = new_unix_ts,
		.prev_unix_ts = prev_unix_ts,
	};

	int ret = append_frame_locked(FLASH_LOG_SCHEMA_TIME_ANCHOR, flags, &p, sizeof(p));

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
	out->head_sector = head_sector;
	out->head_offset = head_offset;
	out->next_seq = next_seq;
	out->buffered_bytes = ram_used;
	(void)k_mutex_unlock(&flog_mutex);
}

size_t flash_log_load_recent_env(int16_t *temp_x10_out, uint8_t *rh_out, size_t max_samples)
{
	if (!flog_ready || temp_x10_out == NULL || rh_out == NULL || max_samples == 0U) {
		return 0U;
	}

	(void)k_mutex_lock(&flog_mutex, K_FOREVER);

	/* Walk backward sector-by-sector from head_sector (up to 16 sectors ~= 2,200 recs) */
	size_t found = 0U;
	uint32_t max_sectors = 16U;

	for (uint32_t step = 0U; step < max_sectors && found < max_samples; step++) {
		uint32_t sect = (head_sector + FLASH_LOG_NUM_SECTORS - step) %
				FLASH_LOG_NUM_SECTORS;
		off_t addr = (off_t)(FLASH_PART_LOG_OFFSET + sect * FLASH_LOG_SECTOR_SIZE);

		if (flash_read(ext_flash, addr, sect_scratch, sizeof(sect_scratch)) != 0) {
			break;
		}

		/* Collect all valid v1 env records in this sector (forward), then append newest-first */
		int16_t s_t[160];
		uint8_t s_h[160];
		size_t s_cnt = 0U;
		size_t off = 0U;

		while (off < FLASH_LOG_SECTOR_SIZE && s_cnt < ARRAY_SIZE(s_t)) {
			struct flash_log_hdr hdr;
			size_t f_len = 0U;

			if (!parse_frame_from_buf(&sect_scratch[off], FLASH_LOG_SECTOR_SIZE - off,
						  &hdr, NULL, &f_len)) {
				break;
			}
			if (hdr.schema_ver == FLASH_LOG_SCHEMA_SENSOR_1MIN &&
			    hdr.payload_len >= sizeof(struct flash_log_sensor_v1) &&
			    (hdr.flags & FLASH_LOG_FLAG_ENV_VALID) != 0U) {
				struct flash_log_sensor_v1 sv1;

				memcpy(&sv1, &sect_scratch[off + FLASH_LOG_HDR_SIZE], sizeof(sv1));
				s_t[s_cnt] = (int16_t)(sv1.temp_c_x100 / 10);
				s_h[s_cnt] = (uint8_t)CLAMP((int)(sv1.rh_pct_x100 / 100U), 0, 100);
				s_cnt++;
			}
			off += f_len;
		}

		if (off == 0U && step > 0U) {
			break; /* Hit erased sector before wrap */
		}

		for (int i = (int)s_cnt - 1; i >= 0 && found < max_samples; i--) {
			temp_x10_out[found] = s_t[i];
			rh_out[found] = s_h[i];
			found++;
		}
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
