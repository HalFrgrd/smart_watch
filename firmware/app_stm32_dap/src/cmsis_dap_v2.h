/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Self-contained ARM CMSIS-DAP v2.1.0 + STM32L4 Fast Direct-Register SWD Engine
 * for SmartWatch rev13 (U2 STM32L432KBU6 -> U1 nRF54L15).
 */

#ifndef SMARTWATCH_CMSIS_DAP_V2_H_
#define SMARTWATCH_CMSIS_DAP_V2_H_

#include <stdint.h>
#include <stdbool.h>
#include <zephyr/usb/usbd.h>

/* Vendor command 0x80 with payload "DFU!" reboots STM32 into ST ROM USB DFU (0x1FFF0000) */
#define SMARTWATCH_DAP_VENDOR_ENTER_DFU 0x80U

/* Initialize SWD pins in safe High-Z state */
void smartwatch_swd_hw_init(void);

/* Put SWD pins in High-Z state (used on disconnect / sleep) */
void smartwatch_swd_hw_off(void);

/* Callback implemented in main.c to schedule clean reboot into ST ROM USB DFU */
void smartwatch_request_rom_dfu_reboot(void);

/*
 * Callback implemented in main.c: warns U1 (nRF54L15) via PB7 + SPI_BRIDGE_STATUS_PREP_FLASH
 * before DAP_Connect returns, waiting up to `timeout_ms` for U1's SPI_A `ACK` so U1 can save
 * current wall-clock time, fuel-gauge state, and LittleFS RAM log buffer before halt/reset.
 */
void smartwatch_dap_pre_flash_checkpoint(uint32_t timeout_ms);

/* Returns true if CMSIS-DAP is currently connected in an active debug session */
bool smartwatch_dap_is_connected(void);

#endif /* SMARTWATCH_CMSIS_DAP_V2_H_ */
