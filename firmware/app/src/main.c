/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * SmartWatch rev13 Production Firmware Entry & Non-Blocking RTT Developer Console
 * Target: U1 (HJSIP HJ-N54_SIP-L15 / Nordic nRF54L15 @ 128 MHz)
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SEGGER_RTT.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/sys/util.h>
#include <cmsis_core.h>

#include "app_mgr/app_mgr.h"
#include "build_info.h"
#include "events/watch_events.h"
#include "hal/imu_mag_ll.h"
#include "hal/lpm013m126a.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/flash_log.h"
#include "managers/hr_mgr.h"
#include "managers/input_mgr.h"
#include "managers/power_mgr.h"
#include "managers/sensor_mgr.h"
#include "managers/sports_mgr.h"
#include "managers/stm32_mgr.h"
#include "managers/time_mgr.h"
#include "ui/night_moon_view.h"

/* =========================================================================
 * Non-Blocking RTT Developer Shell (Active Only When USB_DOCKED or Attached)
 * ========================================================================= */
static void print_rtt_help(void)
{
	printk("\n--- SmartWatch rev13 OS RTT Commands ---\n");
	printk("  status                : Show Power, Fuel Gauge, BLE, Time & Screen\n");
	printk("  next / screen [0..7]  : Cycle or jump to screen (Clock/Weather/Cube/Sports/Tunes/Media/Settings/Sensors)\n");
	printk("  ble [adv|on|off]      : Cycle or set BLE mode\n");
	printk("  hr [scan|stop|disc]   : Scan for Polar/HRS monitors or disconnect HR sensor\n");
	printk("  spi [0..5]            : Cycle or set LCD SPI clock (2.0M..6.4M)\n");
	printk("  bl                    : Trigger 5-second white cutout backlight\n");
	printk("  beep / tune           : Play buzzer chirp or 'Morning Mood' startup tune\n");
	printk("  dangerous_time_set YYYY-MM-DD HH:MM : Override clock & save to RRAM (may skew logs)\n");
	printk("  btn <1..4> [long]     : Inject virtual button press (1=TR,2=TL,3=BL,4=BR)\n");
	printk("  bmi [reset [N]]       : BMI270 register + step counter diag (or reset daily steps)\n");
	printk("  ls / tail / logsteps  : List /lfs files, tail latest JSON, or dump step/boot history\n");
	printk("  reboot                : Save state & cold-reboot nRF54L15\n");
	printk("  help                  : Show this command list\n\n");
}

static void print_rtt_status(void)
{
	struct watch_power_msg pwr;
	struct watch_ble_msg ble;
	struct watch_time_msg tm;
	struct watch_sensor_msg sen;
	struct watch_hr_msg hr;
	struct sports_session_snapshot sp;

	power_mgr_get_snapshot(&pwr);
	ble_mgr_get_snapshot(&ble);
	time_mgr_get_now(&tm);
	sensor_mgr_get_snapshot(&sen);
	hr_mgr_get_snapshot(&hr);
	sports_mgr_get_snapshot(&sp);

	printk("\n=== SmartWatch rev13 Live Status ===\n");
	printk("  Power SMF : %s (VBUS=%s, Chg=%d)\n",
	       app_mgr_power_state_str(app_mgr_get_power_state()),
	       pwr.vbus_present ? "USB" : "BATTERY",
	       (int)pwr.chg_state);
	printk("  Battery   : %.3f V | %+.2f mA | SoC=%.1f%% | SoH=%.1f%% | TTE=%d min | TTF=%d min\n",
	       (double)pwr.vbat_v, (double)pwr.ibat_ma,
	       (double)pwr.soc_pct, (double)pwr.soh_pct,
	       (int)pwr.tte_min, (int)pwr.ttf_min);
	printk("  BLE       : mode=%s | state=%s | gear=%s\n",
	       ble_mgr_mode_str(ble.mode),
	       ble_mgr_state_short_str(ble.state),
	       ble.fast_gear ? "FAST(USB)" :
			       (ble.night_gear ? "NIGHT(LP)" : "LOW-PWR(BAT)"));
	if (hr.batt_pct <= 100U) {
		printk("  HR Sensor : state=%s | bpm=%u | batt=%u%% | Sports=%s (#%u, %us)\n",
		       hr_mgr_state_str(hr.state), (unsigned int)hr.bpm,
		       (unsigned int)hr.batt_pct, sports_mgr_state_str(sp.state),
		       (unsigned int)sp.session_id, (unsigned int)sp.elapsed_sec);
	} else {
		printk("  HR Sensor : state=%s | bpm=%u | batt=--%% | Sports=%s (#%u, %us)\n",
		       hr_mgr_state_str(hr.state), (unsigned int)hr.bpm,
		       sports_mgr_state_str(sp.state),
		       (unsigned int)sp.session_id, (unsigned int)sp.elapsed_sec);
	}
	printk("  Screen    : [%u/%u] %s | Sound=%s | Light=%s | SPI=%s\n",
	       (unsigned int)app_mgr_get_active_index(),
	       (unsigned int)app_mgr_get_app_count(),
	       app_mgr_get_active_name(),
	       feedback_mgr_get_sound_enabled() ? "ON" : "OFF",
	       feedback_mgr_light_level_str(feedback_mgr_get_light_level()),
	       lpm_get_spi_speed_label(lpm_get_spi_speed_idx()));
	int16_t tz_m = time_mgr_get_tz_offset_min();
	int tz_abs = (tz_m < 0) ? -tz_m : tz_m;

	printk("  Calendar  : %04u-%02u-%02u (%s) %02u:%02u:%02u (UTC%c%d:%02d | utc=%u)\n",
	       tm.year, tm.month, tm.mday, time_mgr_wday_short(tm.wday),
	       tm.hour, tm.min, tm.sec,
	       (tz_m < 0) ? '-' : '+', tz_abs / 60, tz_abs % 60,
	       (unsigned int)time_mgr_get_unix_sec());
	struct flash_log_info fl;

	flash_log_get_info(&fl);
	printk("  Firmware  : %s | built %s | up %llds\n",
	       build_info_git_hash(), build_info_build_time(),
	       (long long)(k_uptime_get() / 1000LL));
	printk("  Sensors   : %.2f C, %.1f %%RH | Steps=%u | BMM150=%s | StuckBtns=0x%02X\n",
	       (double)sen.temp_c, (double)sen.rh_pct,
	       (unsigned int)sen.steps,
	       imu_mag_ll_has_bmm150() ? "OK" : "N/A",
	       input_mgr_get_stuck_mask());
	printk("  FlashLog  : %s | boot=#%u | segs=%u | %u/%u KB | b%05u_%03u.hssf (%u B) | recs=%u | ram=%uB\n\n",
	       fl.ready ? "HSSF OK" : (fl.mounting ? "MOUNTING" : "ERR"),
	       (unsigned int)fl.boot_id,
	       (unsigned int)fl.file_count,
	       fl.fs_used_kb, fl.fs_total_kb,
	       (unsigned int)fl.boot_id, (unsigned int)fl.active_file_seq,
	       fl.active_file_bytes,
	       fl.record_count, (unsigned int)fl.buffered_bytes);
}

static void handle_rtt_cmd(char *line)
{
	while (*line != '\0' && isspace((unsigned char)*line)) {
		line++;
	}
	size_t len = strlen(line);

	while (len > 0U && isspace((unsigned char)line[len - 1U])) {
		line[--len] = '\0';
	}
	if (len == 0U) {
		return;
	}

	if (strcmp(line, "h") == 0 || strcmp(line, "help") == 0 || strcmp(line, "?") == 0) {
		print_rtt_help();
	} else if (strcmp(line, "s") == 0 || strcmp(line, "status") == 0) {
		print_rtt_status();
	} else if (strcmp(line, "next") == 0) {
		app_mgr_cycle_next_screen();
		printk("[UI] Cycled to next screen.\n");
	} else if (strncmp(line, "screen", 6) == 0) {
		const char *arg = line + 6;

		while (*arg != '\0' && isspace((unsigned char)*arg)) {
			arg++;
		}
		if (*arg == '\0') {
			app_mgr_cycle_next_screen();
			printk("[UI] Cycled to next screen.\n");
		} else {
			int idx = atoi(arg);

			if (idx >= 0) {
				app_mgr_request_screen((size_t)idx);
				printk("[UI] Requested screen %d.\n", idx);
			}
		}
	} else if (strncmp(line, "ble", 3) == 0) {
		const char *arg = line + 3;

		while (*arg != '\0' && isspace((unsigned char)*arg)) {
			arg++;
		}
		if (*arg == '\0') {
			ble_mgr_cycle_mode();
		} else if (strcmp(arg, "adv") == 0) {
			ble_mgr_set_mode(WATCH_BLE_MODE_ADV);
		} else if (strcmp(arg, "on") == 0) {
			ble_mgr_set_mode(WATCH_BLE_MODE_ON);
		} else if (strcmp(arg, "off") == 0) {
			ble_mgr_set_mode(WATCH_BLE_MODE_OFF);
		}
		printk("[BLE] Target mode -> %s\n", ble_mgr_mode_str(ble_mgr_get_mode()));
	} else if (strcmp(line, "hr") == 0 || strncmp(line, "hr ", 3) == 0) {
		const char *arg = line + 2;

		while (*arg != '\0' && isspace((unsigned char)*arg)) {
			arg++;
		}
		if (strcmp(arg, "scan") == 0) {
			int err = hr_mgr_start_scan();

			printk("[HR] Start scan -> err=%d\n", err);
		} else if (strcmp(arg, "stop") == 0) {
			hr_mgr_stop_scan();
			printk("[HR] Scan stopped.\n");
		} else if (strcmp(arg, "disc") == 0) {
			hr_mgr_disconnect();
			printk("[HR] Disconnected.\n");
		} else {
			struct hr_scan_device devs[HR_SCAN_MAX_DEVICES];
			size_t n = hr_mgr_get_scan_list(devs, HR_SCAN_MAX_DEVICES);
			struct watch_hr_msg h;

			hr_mgr_get_snapshot(&h);
			printk("[HR] state=%s bpm=%u batt=%u%% found=%u\n",
			       hr_mgr_state_str(h.state), (unsigned int)h.bpm,
			       (unsigned int)h.batt_pct, (unsigned int)n);
			for (size_t i = 0U; i < n; i++) {
				printk("  [%u] %s (%s, %d dBm%s)\n",
				       (unsigned int)i, devs[i].name, devs[i].addr_str,
				       (int)devs[i].rssi_dbm,
				       devs[i].is_saved ? ", SAVED" : "");
			}
		}
	} else if (strcmp(line, "spi") == 0 || strncmp(line, "spi ", 4) == 0) {
		const char *arg = line + 3;

		while (*arg != '\0' && isspace((unsigned char)*arg)) {
			arg++;
		}
		if (*arg == '\0') {
			(void)lpm_cycle_spi_speed();
		} else {
			int idx = atoi(arg);

			if (idx >= 0 && idx < (int)LPM_SPI_SPEED_COUNT) {
				(void)lpm_set_spi_speed_idx((uint8_t)idx);
			}
		}
		printk("[LCD] SPI clock -> %s (%u Hz)\n",
		       lpm_get_spi_speed_label(lpm_get_spi_speed_idx()),
		       (unsigned int)lpm_get_spi_freq_hz());
	} else if (strcmp(line, "bl") == 0) {
		feedback_mgr_trigger_backlight_5s();
		printk("[BL] 5-second white cutout backlight ON.\n");
	} else if (strcmp(line, "beep") == 0) {
		feedback_mgr_chirp();
		printk("[SND] Buzzer chirp triggered.\n");
	} else if (strcmp(line, "tune") == 0) {
		feedback_mgr_play_morning_mood();
		printk("[SND] Playing Grieg 'Morning Mood' (~10s)...\n");
	} else if (strncmp(line, "dangerous_time_set ", 19) == 0) {
		unsigned int y = 0U, m = 0U, d = 0U, hh = 0U, mm = 0U, ss = 0U;
		int matched = sscanf(line + 19, "%u-%u-%u %u:%u:%u", &y, &m, &d, &hh, &mm, &ss);

		if (matched >= 5 &&
		    time_mgr_set_datetime((uint16_t)y, (uint8_t)m, (uint8_t)d,
					  (uint8_t)hh, (uint8_t)mm,
					  (matched >= 6) ? (uint8_t)ss : 0U) == 0) {
			printk("[TIME] Manually overridden -> %04u-%02u-%02u %02u:%02u:%02u\n",
			       y, m, d, hh, mm, (matched >= 6) ? ss : 0U);
		} else {
			printk("[TIME] Usage: dangerous_time_set YYYY-MM-DD HH:MM[:SS]\n");
		}
	} else if (strncmp(line, "btn ", 4) == 0) {
		int b = atoi(line + 4);
		bool is_long = (strstr(line + 4, "long") != NULL);

		if (b >= 1 && b <= 4) {
			input_mgr_inject_event((enum watch_button_id)(b - 1),
					       is_long ? WATCH_INPUT_LONG_PRESS
						       : WATCH_INPUT_SHORT_PRESS);
			printk("[BTN] Injected SW_%d %s press.\n", b,
			       is_long ? "LONG" : "SHORT");
		}
	} else if (strcmp(line, "bmi") == 0 || strncmp(line, "bmi ", 4) == 0) {
		const char *arg = line + 3;

		while (*arg != '\0' && isspace((unsigned char)*arg)) {
			arg++;
		}
		if (strncmp(arg, "reset", 5) == 0) {
			const char *val_str = arg + 5;

			while (*val_str != '\0' && isspace((unsigned char)*val_str)) {
				val_str++;
			}
			uint32_t new_steps = (*val_str != '\0')
						     ? (uint32_t)strtoul(val_str, NULL, 10)
						     : 0U;

			sensor_mgr_reset_daily_steps(new_steps);
			printk("[BMI] Daily step total reset to %u (saved to RRAM).\n",
			       (unsigned int)new_steps);
		} else {
			sensor_mgr_rtt_diag();
		}
	} else if (strcmp(line, "ls") == 0) {
		flash_log_rtt_list_files();
	} else if (strcmp(line, "tail") == 0 || strncmp(line, "tail ", 5) == 0) {
		int n = (strlen(line) > 5U) ? atoi(line + 5) : 8;

		if (n < 1) {
			n = 8;
		} else if (n > 20) {
			n = 20;
		}
		flash_log_rtt_tail((uint8_t)n);
	} else if (strcmp(line, "logsteps") == 0) {
		flash_log_rtt_dump_steps();
	} else if (strcmp(line, "sfdp") == 0) {
		const struct device *fdev = DEVICE_DT_GET(DT_NODELABEL(w25q512jv));
		uint8_t jid[3] = { 0 };
		uint8_t hdr[8] = { 0 };

		if (!device_is_ready(fdev)) {
			printk("[SFDP] flash not ready\n");
		} else {
			(void)flash_read_jedec_id(fdev, jid);
			printk("[SFDP] jedec-id = [%02x %02x %02x]\n", jid[0], jid[1], jid[2]);
			if (flash_sfdp_read(fdev, 0, hdr, sizeof(hdr)) == 0 &&
			    hdr[0] == 'S' && hdr[1] == 'F' && hdr[2] == 'D' && hdr[3] == 'P') {
				uint8_t nph = hdr[6] + 1U;

				printk("[SFDP] rev=%u.%u tables=%u\n", hdr[5], hdr[4], nph);
				for (uint8_t t = 0U; t < nph && t < 8U; t++) {
					uint8_t ph[8] = { 0 };

					if (flash_sfdp_read(fdev, 8U + t * 8U, ph, sizeof(ph)) != 0) {
						break;
					}
					uint16_t pid = ((uint16_t)ph[7] << 8) | ph[0];
					uint8_t dw_len = ph[3];
					uint32_t ptr = ph[4] | ((uint32_t)ph[5] << 8) |
						       ((uint32_t)ph[6] << 16);
					uint8_t tbl[128] = { 0 };
					size_t blen = MIN((size_t)dw_len * 4U, sizeof(tbl));

					if (flash_sfdp_read(fdev, (off_t)ptr, tbl, blen) == 0) {
						printk("[SFDP] id=0x%04x rev=%u.%u ptr=0x%x len=%u B:\n ",
						       pid, ph[2], ph[1], (unsigned int)ptr,
						       (unsigned int)blen);
						for (size_t k = 0U; k < blen; k++) {
							printk(" %02x", tbl[k]);
							if (((k + 1U) % 16U) == 0U && (k + 1U) < blen) {
								printk("\n ");
							}
						}
						printk("\n");
					}
				}
			} else {
				printk("[SFDP] header read failed\n");
			}
		}
	} else if (strcmp(line, "reboot") == 0) {
		power_mgr_reboot();
	} else {
		printk("Unknown command '%s' (type 'help')\n", line);
	}
}

static void on_flash_log_ready(void)
{
	sensor_mgr_on_flash_log_ready();
	sports_mgr_on_flash_log_ready();
	night_moon_view_on_flash_log_ready();
}

int main(void)
{
	printk("\n============================================================\n");
	printk("  SmartWatch rev13 OS  (nRF54L15 @ 128 MHz, Zbus + SMF)\n");
	printk("============================================================\n");

	if (IS_ENABLED(CONFIG_SETTINGS)) {
		(void)settings_subsys_init();
	}

	/* 1. Initialize MIP Display HAL (90 deg CW default for B.Cu watch face) */
	(void)lpm013m126a_init();
	lpm_set_rotation(90U);

	/* 2. Initialize Decoupled System Managers (fast boot path — /lfs mounts in background) */
	(void)time_mgr_init();
	(void)sensor_mgr_init();
	(void)feedback_mgr_init();
	(void)ble_mgr_init();
	(void)sports_mgr_init();
	(void)hr_mgr_init();
	(void)power_mgr_init();
	(void)stm32_mgr_init();
	(void)input_mgr_init();

	/* 3. Launch Unified SMF + Iterable Watch App UI Thread immediately (< 1 s to Clock) */
	(void)app_mgr_start();
	k_msleep(50); /* Allow ui_app thread to enter initial SMF state & screen */

	/* 4. Mount /lfs & backfill 24h sensor + recent sports history asynchronously */
	(void)flash_log_init_async(on_flash_log_ready);

	/* 4. Play non-blocking ~10s Grieg 'Morning Mood' power-on melody (if SOUND=ON) */
	feedback_mgr_play_morning_mood();

	print_rtt_status();
	printk("RTT console ready (type 'help' for commands).\n");

	/*
	 * Low-overhead RTT console loop:
	 *   - When USB_DOCKED or debugger attached, polls RTT every 25 ms for instant commands.
	 *   - On untethered battery, sleeps 1,000 ms (~0.001% CPU) so battery idle drain is untouched.
	 *   - Note: Always end RTT responses with '\n' (no bare prompt without '\n') so probe-rs
	 *     line-buffered terminals flush every command response immediately.
	 */
	char cmd_buf[64];
	size_t cmd_len = 0U;

	while (1) {
		char rx[16];
		unsigned int n = SEGGER_RTT_Read(0U, rx, sizeof(rx));

		for (unsigned int i = 0U; i < n; i++) {
			char ch = rx[i];

			if (ch == '\r' || ch == '\n') {
				cmd_buf[cmd_len] = '\0';
				if (cmd_len > 0U) {
					for (size_t k = 0U; k < cmd_len; k++) {
						cmd_buf[k] = (char)tolower(
							(unsigned char)cmd_buf[k]);
					}
					handle_rtt_cmd(cmd_buf);
					cmd_len = 0U;
				}
			} else if ((ch == '\b' || ch == 0x7FU) && cmd_len > 0U) {
				cmd_len--;
			} else if (cmd_len < (sizeof(cmd_buf) - 1U) &&
				   (unsigned char)ch >= 0x20U) {
				cmd_buf[cmd_len++] = ch;
			}
		}

		bool dbg_attached = ((CoreDebug->DHCSR & CoreDebug_DHCSR_C_DEBUGEN_Msk) != 0U);

		if (app_mgr_get_power_state() == WATCH_POWER_USB_DOCKED || dbg_attached) {
			k_msleep(25);
		} else {
			k_msleep(1000);
		}
	}

	return 0;
}
