/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Audited ARM CMSIS-DAP v2.1.0 USB Bulk Responder + STM32L4 Direct-Register SWD
 *
 * Hardware mapping on SmartWatch rev13 (U2 STM32L432KBU6):
 *   - PA1 (Pin 7):  NRF_SWDCLK (via R15 = 470 Ohm -> U1 Pad 28)
 *   - PA2 (Pin 8):  NRF_SWDIO  (via R16 = 470 Ohm -> U1 Pad 2)
 *   - PB6 (Pin 29): NRF_nRESET (Open-Drain        -> U1 Pad 37)
 *
 * Key fixes over upstream Zephyr experimental subsys/dap:
 *   1. Correct LSB-first bit packing in DAP_SWD_Sequence (0x1D) input cycles
 *      (essential for probe-rs ADIv6 / multi-drop / Dormant-to-SWD on nRF54L15).
 *   2. True open-drain drive on PB6 (NRF_nRESET) + DAP_ResetTarget support.
 *   3. Full High-Z (Analog, no pull) isolation on PA1, PA2, PB6 when idle/disconnected.
 *   4. Vendor command 0x80 ("DFU!") to enter ST factory ROM USB DFU over USB
 *      without needing physical BOOT0 jumpering or soldered buttons.
 */

#include "cmsis_dap_v2.h"

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/drivers/usb/udc.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>
#include <zephyr/usb/usbd.h>

#include <stm32_ll_bus.h>
#include <stm32_ll_gpio.h>

/* =========================================================================
 * Pin Definitions (Compile-time checked against app.overlay)
 * ========================================================================= */
#define USER_NODE DT_PATH(zephyr_user)

BUILD_ASSERT(DT_GPIO_PIN(USER_NODE, swd_clk_gpios) == 1, "NRF_SWDCLK must be PA1");
BUILD_ASSERT(DT_GPIO_PIN(USER_NODE, swd_dio_gpios) == 2, "NRF_SWDIO must be PA2");
BUILD_ASSERT(DT_GPIO_PIN(USER_NODE, swd_nreset_gpios) == 6, "NRF_nRESET must be PB6");

#define SWCLK_PORT   GPIOA
#define SWCLK_PIN    LL_GPIO_PIN_1
#define SWCLK_BIT    1U

#define SWDIO_PORT   GPIOA
#define SWDIO_PIN    LL_GPIO_PIN_2
#define SWDIO_BIT    2U

#define NRESET_PORT  GPIOB
#define NRESET_PIN   LL_GPIO_PIN_6
#define NRESET_BIT   6U

/* =========================================================================
 * CMSIS-DAP v2.1.0 Protocol Constants
 * ========================================================================= */
#define ID_DAP_INFO                 0x00U
#define ID_DAP_HOST_STATUS          0x01U
#define ID_DAP_CONNECT              0x02U
#define ID_DAP_DISCONNECT           0x03U
#define ID_DAP_TRANSFER_CONFIGURE   0x04U
#define ID_DAP_TRANSFER             0x05U
#define ID_DAP_TRANSFER_BLOCK       0x06U
#define ID_DAP_TRANSFER_ABORT       0x07U
#define ID_DAP_WRITE_ABORT          0x08U
#define ID_DAP_DELAY                0x09U
#define ID_DAP_RESET_TARGET         0x0AU
#define ID_DAP_SWJ_PINS             0x10U
#define ID_DAP_SWJ_CLOCK            0x11U
#define ID_DAP_SWJ_SEQUENCE         0x12U
#define ID_DAP_SWD_CONFIGURE        0x13U
#define ID_DAP_JTAG_SEQUENCE        0x14U
#define ID_DAP_JTAG_CONFIGURE       0x15U
#define ID_DAP_JTAG_IDCODE          0x16U
#define ID_DAP_SWO_TRANSPORT        0x17U
#define ID_DAP_SWO_MODE             0x18U
#define ID_DAP_SWO_BAUDRATE         0x19U
#define ID_DAP_SWO_CONTROL          0x1AU
#define ID_DAP_SWO_STATUS           0x1BU
#define ID_DAP_SWO_EXTENDED_STATUS  0x1EU
#define ID_DAP_SWO_DATA             0x1CU
#define ID_DAP_SWD_SEQUENCE         0x1DU
#define ID_DAP_QUEUE_COMMANDS       0x7EU
#define ID_DAP_EXECUTE_COMMANDS     0x7FU
#define ID_DAP_INVALID              0xFFU

/* DAP_Info IDs */
#define DAP_ID_VENDOR               0x01U
#define DAP_ID_PRODUCT              0x02U
#define DAP_ID_SER_NUM              0x03U
#define DAP_ID_CMSIS_DAP_VER        0x04U
#define DAP_ID_DEVICE_VENDOR        0x05U
#define DAP_ID_DEVICE_NAME          0x06U
#define DAP_ID_BOARD_VENDOR         0x07U
#define DAP_ID_BOARD_NAME           0x08U
#define DAP_ID_PRODUCT_FW_VER       0x09U
#define DAP_ID_CAPABILITIES         0xF0U
#define DAP_ID_TIMESTAMP_CLOCK      0xF1U
#define DAP_ID_SWO_BUFFER_SIZE      0xFDU
#define DAP_ID_PACKET_COUNT         0xFEU
#define DAP_ID_PACKET_SIZE          0xFFU

/* Status & Port Constants */
#define DAP_OK                      0x00U
#define DAP_ERROR                   0xFFU

#define DAP_PORT_AUTODETECT         0x00U
#define DAP_PORT_DISABLED           0x00U
#define DAP_PORT_SWD                0x01U
#define DAP_PORT_JTAG               0x02U

/* Capabilities byte 0 (ARM CMSIS-DAP spec: Bit 0 = SWD; Bit 2 is SWO_UART, NOT SWD_Sequence!) */
#define DAP_CAP_SWD                 BIT(0)

/* SWJ_Pins bit definitions */
#define DAP_SWJ_SWCLK_TCK           BIT(0)
#define DAP_SWJ_SWDIO_TMS           BIT(1)
#define DAP_SWJ_nRESET              BIT(7)

/* SWD Transfer Request & ACK bits */
#define DAP_TRANSFER_APnDP          BIT(0)
#define DAP_TRANSFER_RnW            BIT(1)
#define DAP_TRANSFER_A2             BIT(2)
#define DAP_TRANSFER_A3             BIT(3)
#define DAP_TRANSFER_MATCH_VALUE    BIT(4)
#define DAP_TRANSFER_MATCH_MASK     BIT(5)

#define DAP_TRANSFER_OK             0x01U
#define DAP_TRANSFER_WAIT           0x02U
#define DAP_TRANSFER_FAULT          0x04U
#define DAP_TRANSFER_ERROR          0x08U
#define DAP_TRANSFER_MISMATCH       0x10U

#define DP_ABORT_REQ                0x00U /* APnDP=0, RnW=0, A[3:2]=00 */
#define DP_RDBUFF_REQ               0x0EU /* APnDP=0, RnW=1, A[3:2]=11 */

#define DAP_FS_PACKET_SIZE          64U
#define DAP_PACKET_COUNT            1U

/* Probe Strings */
static const char str_vendor[]       = "SmartWatch";
static const char str_product[]      = "SmartWatch CMSIS-DAP";
static const char str_dap_ver[]      = "2.1.0";
static const char str_dev_vendor[]   = "Nordic Semiconductor";
static const char str_dev_name[]     = "nRF54L15";
static const char str_board_vendor[] = "halfr";
static const char str_board_name[]   = "SmartWatch rev13";
static const char str_fw_ver[]       = "1.0.0";

/* =========================================================================
 * Driver Runtime State
 * ========================================================================= */
static struct {
	bool connected;
	uint8_t debug_port;
	uint8_t turnaround;
	bool data_phase;
	uint8_t idle_cycles;
	uint16_t retry_count;
	uint16_t match_retry;
	uint32_t match_mask;
	uint32_t clock_delay;
	char serial_str[25];
} dap_state = {
	.connected = false,
	.debug_port = DAP_PORT_DISABLED,
	.turnaround = 1U,
	.data_phase = false,
	.idle_cycles = 0U,
	.retry_count = 100U,
	.match_retry = 0U,
	.match_mask = 0U,
	.clock_delay = 20U,
};

bool smartwatch_dap_is_connected(void)
{
	return dap_state.connected;
}

/* =========================================================================
 * Low-Level Direct-Register STM32L4 SWD Primitives (80 MHz Cortex-M4)
 * ========================================================================= */
static ALWAYS_INLINE void swd_delay(uint32_t loops)
{
	if (loops == 0U) {
		return;
	}
	__asm__ volatile (
		"1:\n\t"
		"subs %0, %0, #1\n\t"
		"bne 1b\n\t"
		: "+r" (loops)
		:
		: "cc"
	);
}

static ALWAYS_INLINE void swclk_set(void)
{
	SWCLK_PORT->BSRR = SWCLK_PIN;
}

static ALWAYS_INLINE void swclk_clr(void)
{
	SWCLK_PORT->BRR = SWCLK_PIN;
}

static ALWAYS_INLINE void swdio_set(void)
{
	SWDIO_PORT->BSRR = SWDIO_PIN;
}

static ALWAYS_INLINE void swdio_clr(void)
{
	SWDIO_PORT->BRR = SWDIO_PIN;
}

static ALWAYS_INLINE void swdio_out(uint32_t bit)
{
	if (bit & 1U) {
		swdio_set();
	} else {
		swdio_clr();
	}
}

static ALWAYS_INLINE uint32_t swdio_in(void)
{
	return (SWDIO_PORT->IDR >> SWDIO_BIT) & 1U;
}

static ALWAYS_INLINE void swdio_mode_output(void)
{
	uint32_t moder = SWDIO_PORT->MODER;

	moder &= ~(3UL << (SWDIO_BIT * 2U));
	moder |=  (1UL << (SWDIO_BIT * 2U)); /* General-purpose output */
	SWDIO_PORT->MODER = moder;
}

static ALWAYS_INLINE void swdio_mode_input(void)
{
	uint32_t moder = SWDIO_PORT->MODER;

	moder &= ~(3UL << (SWDIO_BIT * 2U)); /* Input mode (pull-up remains active) */
	SWDIO_PORT->MODER = moder;
}

static ALWAYS_INLINE void swd_clock_cycle(uint32_t delay)
{
	swclk_clr();
	swd_delay(delay);
	swclk_set();
	swd_delay(delay);
}

static ALWAYS_INLINE void swd_write_bit(uint32_t bit, uint32_t delay)
{
	swdio_out(bit);
	swclk_clr();
	swd_delay(delay);
	swclk_set();
	swd_delay(delay);
}

static ALWAYS_INLINE uint32_t swd_read_bit(uint32_t delay)
{
	uint32_t bit;

	swclk_clr();
	swd_delay(delay);
	bit = swdio_in();
	swclk_set();
	swd_delay(delay);
	return bit;
}

static void swd_set_clock_hz(uint32_t freq_hz)
{
	if (freq_hz == 0U) {
		freq_hz = 1000000U;
	}
	/* Cap default max bit-bang rate around ~2 MHz for crisp edges across R15/R16 (470 Ohm) */
	if (freq_hz > 2500000U) {
		dap_state.clock_delay = 4U;
		return;
	}
	/* Each half-cycle executes ~4 CPU clocks overhead + 3*delay clocks at 80 MHz */
	uint32_t half_period_cycles = (80000000UL / 2UL) / freq_hz;

	if (half_period_cycles <= 6U) {
		dap_state.clock_delay = 1U;
	} else {
		dap_state.clock_delay = (half_period_cycles - 4U) / 3U;
		if (dap_state.clock_delay == 0U) {
			dap_state.clock_delay = 1U;
		}
	}
}

void smartwatch_swd_hw_off(void)
{
	LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);
	LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOB);

	/* Put PA1 (SWDCLK), PA2 (SWDIO), and PB6 (nRESET) into High-Z Analog with no pull */
	LL_GPIO_SetPinPull(SWCLK_PORT, SWCLK_PIN, LL_GPIO_PULL_NO);
	LL_GPIO_SetPinMode(SWCLK_PORT, SWCLK_PIN, LL_GPIO_MODE_ANALOG);

	LL_GPIO_SetPinPull(SWDIO_PORT, SWDIO_PIN, LL_GPIO_PULL_NO);
	LL_GPIO_SetPinMode(SWDIO_PORT, SWDIO_PIN, LL_GPIO_MODE_ANALOG);

	NRESET_PORT->BSRR = NRESET_PIN;
	LL_GPIO_SetPinPull(NRESET_PORT, NRESET_PIN, LL_GPIO_PULL_NO);
	LL_GPIO_SetPinMode(NRESET_PORT, NRESET_PIN, LL_GPIO_MODE_ANALOG);
}

static void smartwatch_swd_hw_on(void)
{
	LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);
	LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOB);

	/* SWCLK (PA1): Push-Pull, Very High speed, idle HIGH */
	SWCLK_PORT->BSRR = SWCLK_PIN;
	LL_GPIO_SetPinOutputType(SWCLK_PORT, SWCLK_PIN, LL_GPIO_OUTPUT_PUSHPULL);
	LL_GPIO_SetPinSpeed(SWCLK_PORT, SWCLK_PIN, LL_GPIO_SPEED_FREQ_VERY_HIGH);
	LL_GPIO_SetPinPull(SWCLK_PORT, SWCLK_PIN, LL_GPIO_PULL_NO);
	LL_GPIO_SetPinMode(SWCLK_PORT, SWCLK_PIN, LL_GPIO_MODE_OUTPUT);

	/* SWDIO (PA2): Push-Pull when driving, Pull-Up always active, idle HIGH */
	SWDIO_PORT->BSRR = SWDIO_PIN;
	LL_GPIO_SetPinOutputType(SWDIO_PORT, SWDIO_PIN, LL_GPIO_OUTPUT_PUSHPULL);
	LL_GPIO_SetPinSpeed(SWDIO_PORT, SWDIO_PIN, LL_GPIO_SPEED_FREQ_VERY_HIGH);
	LL_GPIO_SetPinPull(SWDIO_PORT, SWDIO_PIN, LL_GPIO_PULL_UP);
	LL_GPIO_SetPinMode(SWDIO_PORT, SWDIO_PIN, LL_GPIO_MODE_OUTPUT);

	/* nRESET (PB6): True Open-Drain, de-asserted (1 = High-Z; nRF54L15 has internal pull-up) */
	NRESET_PORT->BSRR = NRESET_PIN;
	LL_GPIO_SetPinOutputType(NRESET_PORT, NRESET_PIN, LL_GPIO_OUTPUT_OPENDRAIN);
	LL_GPIO_SetPinSpeed(NRESET_PORT, NRESET_PIN, LL_GPIO_SPEED_FREQ_LOW);
	LL_GPIO_SetPinPull(NRESET_PORT, NRESET_PIN, LL_GPIO_PULL_UP);
	LL_GPIO_SetPinMode(NRESET_PORT, NRESET_PIN, LL_GPIO_MODE_OUTPUT);
}

void smartwatch_swd_hw_init(void)
{
	uint8_t uid[12] = {0};
	ssize_t len = hwinfo_get_device_id(uid, sizeof(uid));

	if (len > 0) {
		static const char hex[] = "0123456789ABCDEF";
		size_t pos = 0U;

		for (ssize_t i = 0; i < len && (pos + 2U) < sizeof(dap_state.serial_str); i++) {
			dap_state.serial_str[pos++] = hex[(uid[i] >> 4) & 0x0FU];
			dap_state.serial_str[pos++] = hex[uid[i] & 0x0FU];
		}
		dap_state.serial_str[pos] = '\0';
	} else {
		strcpy(dap_state.serial_str, "SWREV13DAP01");
	}

	swd_set_clock_hz(1000000U);
	smartwatch_swd_hw_off();
}

/* =========================================================================
 * Single 32-bit SWD Bus Transaction
 * ========================================================================= */
static uint8_t swd_transfer_once(uint8_t req, uint32_t *data)
{
	const uint32_t delay = dap_state.clock_delay;
	const uint8_t trn = dap_state.turnaround;
	uint32_t ack;
	uint32_t bit;
	uint32_t val;
	uint32_t parity;
	uint32_t n;

	/* Build 8-bit SWD header: Start(1) | APnDP | RnW | A2 | A3 | Parity | Stop(0) | Park(1) */
	uint32_t hdr_bits = req & 0x0FU;
	uint32_t hdr_parity = (uint32_t)__builtin_parity(hdr_bits);
	uint8_t packet = (uint8_t)(0x81U | (hdr_bits << 1) | (hdr_parity << 5));

	unsigned int key = irq_lock();

	swdio_mode_output();
	for (n = 0U; n < 8U; n++) {
		swd_write_bit(packet >> n, delay);
	}

	/* Turnaround -> Target drives ACK */
	swdio_mode_input();
	for (n = 0U; n < trn; n++) {
		swd_clock_cycle(delay);
	}

	/* Read 3-bit ACK (LSB-first) */
	ack  = swd_read_bit(delay);
	ack |= swd_read_bit(delay) << 1;
	ack |= swd_read_bit(delay) << 2;

	if (ack == DAP_TRANSFER_OK) {
		if (req & DAP_TRANSFER_RnW) {
			/* Read 32-bit data (LSB-first) + parity */
			val = 0U;
			for (n = 0U; n < 32U; n++) {
				bit = swd_read_bit(delay);
				val |= (bit << n);
			}
			parity = swd_read_bit(delay);

			/* Turnaround -> Host resumes driving SWDIO */
			for (n = 0U; n < trn; n++) {
				swd_clock_cycle(delay);
			}
			swdio_mode_output();

			if (((uint32_t)__builtin_parity(val) ^ parity) & 1U) {
				ack = DAP_TRANSFER_ERROR;
			}
			if (data != NULL) {
				*data = val;
			}
		} else {
			/* Turnaround -> Host drives 32-bit data + parity */
			for (n = 0U; n < trn; n++) {
				swd_clock_cycle(delay);
			}
			swdio_mode_output();

			val = (data != NULL) ? *data : 0U;
			parity = (uint32_t)__builtin_parity(val);
			for (n = 0U; n < 32U; n++) {
				swd_write_bit(val >> n, delay);
			}
			swd_write_bit(parity, delay);
		}

		/* Optional trailing idle cycles with SWDIO = 0 */
		if (dap_state.idle_cycles > 0U) {
			swdio_clr();
			for (n = 0U; n < dap_state.idle_cycles; n++) {
				swd_clock_cycle(delay);
			}
		}
		swdio_set();
		irq_unlock(key);
		return (uint8_t)ack;
	}

	if (ack == DAP_TRANSFER_WAIT || ack == DAP_TRANSFER_FAULT) {
		if (dap_state.data_phase && (req & DAP_TRANSFER_RnW)) {
			for (n = 0U; n < (32U + 1U + trn); n++) {
				swd_clock_cycle(delay);
			}
			swdio_mode_output();
		} else if (dap_state.data_phase && !(req & DAP_TRANSFER_RnW)) {
			for (n = 0U; n < trn; n++) {
				swd_clock_cycle(delay);
			}
			swdio_mode_output();
			swdio_clr();
			for (n = 0U; n < (32U + 1U); n++) {
				swd_clock_cycle(delay);
			}
		} else {
			for (n = 0U; n < trn; n++) {
				swd_clock_cycle(delay);
			}
			swdio_mode_output();
		}
		swdio_set();
		irq_unlock(key);
		return (uint8_t)ack;
	}

	/* Protocol error / unacknowledged frame: back off 32 + 1 + trn clocks */
	for (n = 0U; n < (trn + 32U + 1U); n++) {
		swd_clock_cycle(delay);
	}
	swdio_mode_output();
	swdio_set();
	irq_unlock(key);
	return (uint8_t)ack;
}

static uint8_t swd_transfer_retry(uint8_t req, uint32_t *data)
{
	uint32_t retries = dap_state.retry_count;
	uint8_t ack;

	do {
		ack = swd_transfer_once(req, data);
	} while (ack == DAP_TRANSFER_WAIT && retries-- > 0U);

	return ack;
}

/* =========================================================================
 * CMSIS-DAP Command Handlers
 * ========================================================================= */
static void swd_write_bits_raw(uint32_t count, const uint8_t *data)
{
	const uint32_t delay = dap_state.clock_delay;
	unsigned int key = irq_lock();
	uint8_t byte_val = 0U;
	uint32_t bit_idx = 8U;

	swdio_mode_output();
	while (count-- > 0U) {
		if (bit_idx == 8U) {
			byte_val = *data++;
			bit_idx = 0U;
		}
		swd_write_bit(byte_val >> bit_idx, delay);
		bit_idx++;
	}
	irq_unlock(key);
}

static void swd_read_bits_raw(uint32_t count, uint8_t *resp)
{
	const uint32_t delay = dap_state.clock_delay;
	unsigned int key = irq_lock();

	swdio_mode_input();
	while (count > 0U) {
		uint32_t m = (count > 8U) ? 8U : count;
		uint8_t byte_val = 0U;

		/* CMSIS-DAP v2 spec: received bits are packed LSB-first in each byte */
		for (uint32_t k = 0U; k < m; k++) {
			uint32_t bit = swd_read_bit(delay);

			byte_val |= (uint8_t)(bit << k);
		}
		*resp++ = byte_val;
		count -= m;
	}
	irq_unlock(key);
}

static uint16_t handle_dap_info(const uint8_t *req, uint8_t *resp)
{
	uint8_t id = req[0];
	uint8_t *dst = resp + 1;
	uint8_t len = 0U;

	switch (id) {
	case DAP_ID_VENDOR:
		len = sizeof(str_vendor);
		memcpy(dst, str_vendor, len);
		break;
	case DAP_ID_PRODUCT:
		len = sizeof(str_product);
		memcpy(dst, str_product, len);
		break;
	case DAP_ID_SER_NUM:
		len = (uint8_t)(strlen(dap_state.serial_str) + 1U);
		memcpy(dst, dap_state.serial_str, len);
		break;
	case DAP_ID_CMSIS_DAP_VER:
		len = sizeof(str_dap_ver);
		memcpy(dst, str_dap_ver, len);
		break;
	case DAP_ID_DEVICE_VENDOR:
		len = sizeof(str_dev_vendor);
		memcpy(dst, str_dev_vendor, len);
		break;
	case DAP_ID_DEVICE_NAME:
		len = sizeof(str_dev_name);
		memcpy(dst, str_dev_name, len);
		break;
	case DAP_ID_BOARD_VENDOR:
		len = sizeof(str_board_vendor);
		memcpy(dst, str_board_vendor, len);
		break;
	case DAP_ID_BOARD_NAME:
		len = sizeof(str_board_name);
		memcpy(dst, str_board_name, len);
		break;
	case DAP_ID_PRODUCT_FW_VER:
		len = sizeof(str_fw_ver);
		memcpy(dst, str_fw_ver, len);
		break;
	case DAP_ID_CAPABILITIES:
		dst[0] = DAP_CAP_SWD;
		len = 1U;
		break;
	case DAP_ID_PACKET_COUNT:
		dst[0] = DAP_PACKET_COUNT;
		len = 1U;
		break;
	case DAP_ID_PACKET_SIZE:
		sys_put_le16(DAP_FS_PACKET_SIZE, dst);
		len = 2U;
		break;
	default:
		len = 0U;
		break;
	}

	resp[0] = len;
	return (uint16_t)(1U + len);
}

static uint16_t handle_dap_swj_pins(const uint8_t *req, uint8_t *resp)
{
	uint8_t val = req[0];
	uint8_t sel = req[1];
	uint32_t wait_us = sys_get_le32(&req[2]);

	if (!dap_state.connected) {
		resp[0] = DAP_ERROR;
		return 1U;
	}

	if (sel & DAP_SWJ_SWCLK_TCK) {
		if (val & DAP_SWJ_SWCLK_TCK) {
			swclk_set();
		} else {
			swclk_clr();
		}
	}

	if (sel & DAP_SWJ_SWDIO_TMS) {
		swdio_mode_output();
		if (val & DAP_SWJ_SWDIO_TMS) {
			swdio_set();
		} else {
			swdio_clr();
		}
	}

	if (sel & DAP_SWJ_nRESET) {
		if (val & DAP_SWJ_nRESET) {
			NRESET_PORT->BSRR = NRESET_PIN; /* De-assert: Open-drain High-Z */
		} else {
			NRESET_PORT->BRR = NRESET_PIN;  /* Assert: Drive LOW */
		}
	}

	if (wait_us > 0U) {
		if (wait_us > 3000000U) {
			wait_us = 3000000U;
		}
		k_timepoint_t end = sys_timepoint_calc(K_USEC(wait_us));

		do {
			uint8_t cur = 0U;

			if ((SWCLK_PORT->IDR >> SWCLK_BIT) & 1U) {
				cur |= DAP_SWJ_SWCLK_TCK;
			}
			if ((SWDIO_PORT->IDR >> SWDIO_BIT) & 1U) {
				cur |= DAP_SWJ_SWDIO_TMS;
			}
			if ((NRESET_PORT->IDR >> NRESET_BIT) & 1U) {
				cur |= DAP_SWJ_nRESET;
			}
			if ((cur & sel) == (val & sel)) {
				resp[0] = cur;
				return 1U;
			}
		} while (!sys_timepoint_expired(end));
	}

	uint8_t state = 0U;

	if ((SWCLK_PORT->IDR >> SWCLK_BIT) & 1U) {
		state |= DAP_SWJ_SWCLK_TCK;
	}
	if ((SWDIO_PORT->IDR >> SWDIO_BIT) & 1U) {
		state |= DAP_SWJ_SWDIO_TMS;
	}
	if ((NRESET_PORT->IDR >> NRESET_BIT) & 1U) {
		state |= DAP_SWJ_nRESET;
	}

	resp[0] = state;
	return 1U;
}

static uint16_t handle_dap_transfer(const uint8_t *req, uint8_t *resp)
{
	if (!dap_state.connected || dap_state.debug_port != DAP_PORT_SWD) {
		resp[0] = 0U;
		resp[1] = DAP_ERROR;
		return 2U;
	}

	/* req[0] = DAP index (ignored for SWD), req[1] = transfer count */
	uint8_t req_cnt = req[1];
	const uint8_t *req_ptr = req + 2;
	uint8_t *rsp_ptr = resp + 2;
	uint8_t rsp_cnt = 0U;
	uint8_t ack = 0U;
	bool post_read = false;
	uint32_t check_write = 0U;
	uint32_t data = 0U;

	while (req_cnt-- > 0U) {
		uint8_t req_val = *req_ptr++;

		if (req_val & DAP_TRANSFER_RnW) {
			if (post_read) {
				uint8_t xfer_req = req_val;

				if ((req_val & (DAP_TRANSFER_APnDP | DAP_TRANSFER_MATCH_VALUE)) !=
				    DAP_TRANSFER_APnDP) {
					xfer_req = DP_RDBUFF_REQ;
					post_read = false;
				}
				ack = swd_transfer_retry(xfer_req, &data);
				if (ack != DAP_TRANSFER_OK) {
					break;
				}
				sys_put_le32(data, rsp_ptr);
				rsp_ptr += 4;
			}

			if (req_val & DAP_TRANSFER_MATCH_VALUE) {
				uint32_t match_val = sys_get_le32(req_ptr);
				uint32_t match_retry = dap_state.match_retry;

				req_ptr += 4;
				if (req_val & DAP_TRANSFER_APnDP) {
					ack = swd_transfer_retry(req_val, NULL);
					if (ack != DAP_TRANSFER_OK) {
						break;
					}
				}
				do {
					ack = swd_transfer_retry(req_val, &data);
					if (ack != DAP_TRANSFER_OK) {
						break;
					}
				} while (((data & dap_state.match_mask) != match_val) &&
					 match_retry-- > 0U);

				if (ack != DAP_TRANSFER_OK) {
					break;
				}
				if ((data & dap_state.match_mask) != match_val) {
					ack |= DAP_TRANSFER_MISMATCH;
					break;
				}
			} else if (req_val & DAP_TRANSFER_APnDP) {
				if (!post_read) {
					ack = swd_transfer_retry(req_val, NULL);
					if (ack != DAP_TRANSFER_OK) {
						break;
					}
					post_read = true;
				}
			} else {
				ack = swd_transfer_retry(req_val, &data);
				if (ack != DAP_TRANSFER_OK) {
					break;
				}
				sys_put_le32(data, rsp_ptr);
				rsp_ptr += 4;
			}
			check_write = 0U;
		} else {
			if (post_read) {
				ack = swd_transfer_retry(DP_RDBUFF_REQ, &data);
				if (ack != DAP_TRANSFER_OK) {
					break;
				}
				sys_put_le32(data, rsp_ptr);
				rsp_ptr += 4;
				post_read = false;
			}
			data = sys_get_le32(req_ptr);
			req_ptr += 4;
			if (req_val & DAP_TRANSFER_MATCH_MASK) {
				dap_state.match_mask = data;
				ack = DAP_TRANSFER_OK;
			} else {
				ack = swd_transfer_retry(req_val, &data);
				if (ack != DAP_TRANSFER_OK) {
					break;
				}
				check_write = 1U;
			}
		}
		rsp_cnt++;
	}

	if (ack == DAP_TRANSFER_OK) {
		if (post_read) {
			ack = swd_transfer_retry(DP_RDBUFF_REQ, &data);
			if (ack == DAP_TRANSFER_OK) {
				sys_put_le32(data, rsp_ptr);
				rsp_ptr += 4;
			}
		} else if (check_write) {
			ack = swd_transfer_retry(DP_RDBUFF_REQ, NULL);
		}
	}

	resp[0] = rsp_cnt;
	resp[1] = ack;
	return (uint16_t)(rsp_ptr - resp);
}

static uint16_t handle_dap_transfer_block(const uint8_t *req, uint8_t *resp)
{
	if (!dap_state.connected || dap_state.debug_port != DAP_PORT_SWD) {
		sys_put_le16(0U, &resp[0]);
		resp[2] = DAP_TRANSFER_ERROR;
		return 3U;
	}

	uint16_t req_cnt = sys_get_le16(&req[1]);
	uint8_t req_val = req[3];
	const uint8_t *req_ptr = req + 4;
	uint8_t *rsp_ptr = resp + 3;
	uint16_t rsp_cnt = 0U;
	uint8_t ack = 0U;
	uint32_t data = 0U;

	if (req_cnt == 0U) {
		sys_put_le16(0U, &resp[0]);
		resp[2] = 0U;
		return 3U;
	}

	if (req_val & DAP_TRANSFER_RnW) {
		if (req_val & DAP_TRANSFER_APnDP) {
			ack = swd_transfer_retry(req_val, NULL);
			if (ack != DAP_TRANSFER_OK) {
				goto out;
			}
		}
		while (req_cnt-- > 0U) {
			uint8_t xfer_req = req_val;

			if (req_cnt == 0U && (req_val & DAP_TRANSFER_APnDP)) {
				xfer_req = DP_RDBUFF_REQ;
			}
			ack = swd_transfer_retry(xfer_req, &data);
			if (ack != DAP_TRANSFER_OK) {
				goto out;
			}
			sys_put_le32(data, rsp_ptr);
			rsp_ptr += 4;
			rsp_cnt++;
		}
	} else {
		while (req_cnt-- > 0U) {
			data = sys_get_le32(req_ptr);
			req_ptr += 4;
			ack = swd_transfer_retry(req_val, &data);
			if (ack != DAP_TRANSFER_OK) {
				goto out;
			}
			rsp_cnt++;
		}
		ack = swd_transfer_retry(DP_RDBUFF_REQ, NULL);
	}

out:
	sys_put_le16(rsp_cnt, &resp[0]);
	resp[2] = ack;
	return (uint16_t)(rsp_ptr - resp);
}

static uint16_t cmsis_dap_execute(const uint8_t *req, size_t req_len, uint8_t *resp)
{
	if (req_len == 0U) {
		resp[0] = ID_DAP_INVALID;
		return 1U;
	}

	uint8_t cmd = req[0];
	const uint8_t *payload = req + 1;
	uint8_t *out = resp + 1;

	resp[0] = cmd;

	/* Custom SmartWatch vendor escape hatch: 0x80 'D' 'F' 'U' '!' -> reboot to ROM DFU */
	if (cmd == SMARTWATCH_DAP_VENDOR_ENTER_DFU) {
		if (req_len >= 5U &&
		    payload[0] == 'D' && payload[1] == 'F' &&
		    payload[2] == 'U' && payload[3] == '!') {
			smartwatch_request_rom_dfu_reboot();
			out[0] = DAP_OK;
			return 2U;
		}
		out[0] = DAP_ERROR;
		return 2U;
	}

	switch (cmd) {
	case ID_DAP_INFO:
		return (uint16_t)(1U + handle_dap_info(payload, out));

	case ID_DAP_HOST_STATUS:
		out[0] = DAP_OK;
		return 2U;

	case ID_DAP_CONNECT: {
		uint8_t port = (payload[0] == DAP_PORT_AUTODETECT) ? DAP_PORT_SWD : payload[0];

		if (port == DAP_PORT_SWD) {
			/*
			 * Always trigger bounded pre-flash checkpoint (2 s internal cooldown)
			 * even if a prior probe-rs session exited on Ctrl+C without sending
			 * ID_DAP_DISCONNECT (leaving dap_state.connected == true).
			 */
			/*
			 * Hold ID_DAP_CONNECT up to 800 ms (safely below probe-rs's 1000 ms
			 * CMSIS-DAP v2 USB bulk timeout) so U1 completes its coalesced
			 * pre-flash checkpoint before SWD halts the CPU.
			 */
			smartwatch_dap_pre_flash_checkpoint(800U);
			dap_state.debug_port = DAP_PORT_SWD;
			dap_state.connected = true;
			dap_state.turnaround = 1U;
			dap_state.data_phase = false;
			dap_state.idle_cycles = 0U;
			dap_state.retry_count = 100U;
			dap_state.match_retry = 0U;
			dap_state.match_mask = 0U;
			swd_set_clock_hz(1000000U);
			smartwatch_swd_hw_on();
			out[0] = DAP_PORT_SWD;
		} else {
			out[0] = DAP_PORT_DISABLED;
		}
		return 2U;
	}

	case ID_DAP_DISCONNECT:
		dap_state.connected = false;
		dap_state.debug_port = DAP_PORT_DISABLED;
		smartwatch_swd_hw_off();
		out[0] = DAP_OK;
		return 2U;

	case ID_DAP_DELAY: {
		uint16_t delay_us = sys_get_le16(&payload[0]);

		k_busy_wait((uint32_t)delay_us);
		out[0] = DAP_OK;
		return 2U;
	}

	case ID_DAP_RESET_TARGET:
		if (dap_state.connected) {
			NRESET_PORT->BRR = NRESET_PIN;
			k_busy_wait(2000U);
			NRESET_PORT->BSRR = NRESET_PIN;
			k_busy_wait(2000U);
			out[0] = DAP_OK;
			out[1] = 1U;
		} else {
			out[0] = DAP_ERROR;
			out[1] = 0U;
		}
		return 3U;

	case ID_DAP_SWJ_PINS:
		return (uint16_t)(1U + handle_dap_swj_pins(payload, out));

	case ID_DAP_SWJ_CLOCK: {
		uint32_t clk = sys_get_le32(&payload[0]);

		if (clk == 0U) {
			out[0] = DAP_ERROR;
		} else {
			swd_set_clock_hz(clk);
			out[0] = DAP_OK;
		}
		return 2U;
	}

	case ID_DAP_SWJ_SEQUENCE: {
		if (!dap_state.connected) {
			out[0] = DAP_ERROR;
			return 2U;
		}
		uint32_t bits = (payload[0] == 0U) ? 256U : payload[0];

		swd_write_bits_raw(bits, &payload[1]);
		out[0] = DAP_OK;
		return 2U;
	}

	case ID_DAP_SWD_CONFIGURE:
		dap_state.turnaround = (payload[0] & 0x03U) + 1U;
		dap_state.data_phase = (payload[0] & 0x04U) != 0U;
		out[0] = DAP_OK;
		return 2U;

	case ID_DAP_SWD_SEQUENCE: {
		if (!dap_state.connected || dap_state.debug_port != DAP_PORT_SWD) {
			out[0] = DAP_ERROR;
			return 2U;
		}
		uint8_t seq_cnt = payload[0];
		const uint8_t *seq_in = payload + 1;
		uint8_t *seq_out = out + 1;

		out[0] = DAP_OK;
		for (uint8_t i = 0U; i < seq_cnt; i++) {
			uint8_t info = *seq_in++;
			uint32_t cycles = info & 0x3FU;

			if (cycles == 0U) {
				cycles = 64U;
			}
			uint32_t nbytes = (cycles + 7U) >> 3;

			if (info & 0x80U) {
				swd_read_bits_raw(cycles, seq_out);
				seq_out += nbytes;
			} else {
				swd_write_bits_raw(cycles, seq_in);
				seq_in += nbytes;
			}
		}
		return (uint16_t)(1U + (seq_out - out));
	}

	case ID_DAP_TRANSFER_CONFIGURE:
		dap_state.idle_cycles = payload[0];
		dap_state.retry_count = sys_get_le16(&payload[1]);
		dap_state.match_retry = sys_get_le16(&payload[3]);
		out[0] = DAP_OK;
		return 2U;

	case ID_DAP_TRANSFER:
		return (uint16_t)(1U + handle_dap_transfer(payload, out));

	case ID_DAP_TRANSFER_BLOCK:
		return (uint16_t)(1U + handle_dap_transfer_block(payload, out));

	case ID_DAP_TRANSFER_ABORT:
		out[0] = DAP_OK;
		return 2U;

	case ID_DAP_WRITE_ABORT: {
		if (!dap_state.connected || dap_state.debug_port != DAP_PORT_SWD) {
			out[0] = DAP_ERROR;
			return 2U;
		}
		uint32_t abort_val = sys_get_le32(&payload[1]);

		(void)swd_transfer_once(DP_ABORT_REQ, &abort_val);
		out[0] = DAP_OK;
		return 2U;
	}

	default:
		if (cmd >= 0x80U && cmd <= 0x9FU) {
			resp[0] = ID_DAP_INVALID;
			return 1U;
		}
		resp[0] = ID_DAP_INVALID;
		return 1U;
	}
}

/* =========================================================================
 * Zephyr USB Device Stack Next — CMSIS-DAP v2 Bulk Function Class
 * ========================================================================= */
static uint8_t dap_rsp_buf[DAP_FS_PACKET_SIZE];

NET_BUF_POOL_FIXED_DEFINE(sw_dap_pool, 1, 0, sizeof(struct udc_buf_info), NULL);
UDC_STATIC_BUF_DEFINE(sw_dap_iobuf, DAP_FS_PACKET_SIZE);

struct sw_dap_usb_desc {
	struct usb_if_descriptor if0;
	struct usb_ep_descriptor ep_out;
	struct usb_ep_descriptor ep_in;
	struct usb_desc_header nil_desc;
};

struct sw_dap_usb_data {
	struct sw_dap_usb_desc *const desc;
	const struct usb_desc_header **const fs_desc;
	struct usbd_desc_node *const iface_str_nd;
	atomic_t enabled;
};

static struct sw_dap_usb_desc sw_dap_desc_0 = {
	.if0 = {
		.bLength = sizeof(struct usb_if_descriptor),
		.bDescriptorType = USB_DESC_INTERFACE,
		.bInterfaceNumber = 0,
		.bAlternateSetting = 0,
		.bNumEndpoints = 2,
		.bInterfaceClass = USB_BCC_VENDOR,
		.bInterfaceSubClass = 0,
		.bInterfaceProtocol = 0,
		.iInterface = 0,
	},
	.ep_out = {
		.bLength = sizeof(struct usb_ep_descriptor),
		.bDescriptorType = USB_DESC_ENDPOINT,
		.bEndpointAddress = 0x01,
		.bmAttributes = USB_EP_TYPE_BULK,
		.wMaxPacketSize = sys_cpu_to_le16(DAP_FS_PACKET_SIZE),
		.bInterval = 0x00,
	},
	.ep_in = {
		.bLength = sizeof(struct usb_ep_descriptor),
		.bDescriptorType = USB_DESC_ENDPOINT,
		.bEndpointAddress = 0x81,
		.bmAttributes = USB_EP_TYPE_BULK,
		.wMaxPacketSize = sys_cpu_to_le16(DAP_FS_PACKET_SIZE),
		.bInterval = 0x00,
	},
	.nil_desc = {
		.bLength = 0,
		.bDescriptorType = 0,
	},
};

static const struct usb_desc_header *sw_dap_fs_desc_0[] = {
	(struct usb_desc_header *)&sw_dap_desc_0.if0,
	(struct usb_desc_header *)&sw_dap_desc_0.ep_out,
	(struct usb_desc_header *)&sw_dap_desc_0.ep_in,
	(struct usb_desc_header *)&sw_dap_desc_0.nil_desc,
};

USBD_DESC_STRING_DEFINE(sw_dap_iface_str_0, "CMSIS-DAP v2", USBD_DUT_STRING_INTERFACE);

static struct sw_dap_usb_data sw_dap_data_0 = {
	.desc = &sw_dap_desc_0,
	.fs_desc = sw_dap_fs_desc_0,
	.iface_str_nd = &sw_dap_iface_str_0,
};

static struct net_buf *sw_dap_alloc_buf(uint8_t ep)
{
	struct net_buf *buf = net_buf_alloc_with_data(&sw_dap_pool, sw_dap_iobuf,
						      DAP_FS_PACKET_SIZE, K_NO_WAIT);
	if (!buf) {
		return NULL;
	}
	net_buf_reset(buf);
	struct udc_buf_info *bi = udc_get_buf_info(buf);

	memset(bi, 0, sizeof(*bi));
	bi->ep = ep;
	return buf;
}

static int sw_dap_request_cb(struct usbd_class_data *c_data, struct net_buf *buf, int err)
{
	struct usbd_context *uds_ctx = usbd_class_get_ctx(c_data);
	struct sw_dap_usb_data *data = usbd_class_get_private(c_data);
	struct udc_buf_info *bi = (struct udc_buf_info *)net_buf_user_data(buf);

	if (!atomic_test_bit(&data->enabled, 0)) {
		usbd_ep_buf_free(uds_ctx, buf);
		return 0;
	}

	if (err != 0) {
		/* Endpoint abort / clear-halt while USB remains configured: keep ep_out armed */
		memset(bi, 0, sizeof(*bi));
		bi->ep = data->desc->ep_out.bEndpointAddress;
		net_buf_reset(buf);
		if (usbd_ep_enqueue(c_data, buf) != 0) {
			usbd_ep_buf_free(uds_ctx, buf);
		}
		return 0;
	}

	uint8_t ep = bi->ep;

	memset(bi, 0, sizeof(*bi));
	if (ep == data->desc->ep_in.bEndpointAddress) {
		/* Previous IN response sent -> re-arm OUT endpoint for next DAP command */
		bi->ep = data->desc->ep_out.bEndpointAddress;
		net_buf_reset(buf);
	} else {
		/* Received OUT command -> execute CMSIS-DAP and queue IN response */
		uint16_t rsp_len = cmsis_dap_execute(buf->data, buf->len, dap_rsp_buf);

		bi->ep = data->desc->ep_in.bEndpointAddress;
		net_buf_reset(buf);
		net_buf_add_mem(buf, dap_rsp_buf, MIN(rsp_len, net_buf_tailroom(buf)));
	}

	if (usbd_ep_enqueue(c_data, buf) != 0) {
		usbd_ep_buf_free(uds_ctx, buf);
	}
	return 0;
}

static void *sw_dap_get_desc_cb(struct usbd_class_data *const c_data,
				const enum usbd_speed speed)
{
	ARG_UNUSED(speed);
	struct sw_dap_usb_data *data = usbd_class_get_private(c_data);

	return data->fs_desc;
}

static void sw_dap_enable_cb(struct usbd_class_data *const c_data)
{
	struct usbd_context *uds_ctx = usbd_class_get_ctx(c_data);
	struct sw_dap_usb_data *data = usbd_class_get_private(c_data);

	if (!atomic_test_and_set_bit(&data->enabled, 0)) {
		struct net_buf *buf = sw_dap_alloc_buf(data->desc->ep_out.bEndpointAddress);

		if (buf && usbd_ep_enqueue(c_data, buf) != 0) {
			usbd_ep_buf_free(uds_ctx, buf);
		}
	}
}

static void sw_dap_disable_cb(struct usbd_class_data *const c_data)
{
	struct sw_dap_usb_data *data = usbd_class_get_private(c_data);

	atomic_clear_bit(&data->enabled, 0);
	dap_state.connected = false;
	dap_state.debug_port = DAP_PORT_DISABLED;
	smartwatch_swd_hw_off();
}

static int sw_dap_init_cb(struct usbd_class_data *c_data)
{
	struct usbd_context *uds_ctx = usbd_class_get_ctx(c_data);
	struct sw_dap_usb_data *data = usbd_class_get_private(c_data);

	if (usbd_add_descriptor(uds_ctx, data->iface_str_nd) == 0) {
		data->desc->if0.iInterface = usbd_str_desc_get_idx(data->iface_str_nd);
	}
	return 0;
}

static struct usbd_class_api sw_dap_class_api = {
	.request = sw_dap_request_cb,
	.get_desc = sw_dap_get_desc_cb,
	.enable = sw_dap_enable_cb,
	.disable = sw_dap_disable_cb,
	.init = sw_dap_init_cb,
};

USBD_DEFINE_CLASS(smartwatch_cmsis_dap, &sw_dap_class_api, &sw_dap_data_0, NULL);
