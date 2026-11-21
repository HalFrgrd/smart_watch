/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * SmartWatch rev13 Interface & Debug MCU Firmware (U2: STM32L432KBU6)
 *
 * Responsibilities:
 *   1. On-board ARM CMSIS-DAP v2.1.0 hardware debugger for U1 (nRF54L15) over USB 2.0 FS
 *      (VID 0x0d28, PID 0x0204, WinUSB MS OS 2.0 + unique STM32 UID serial number).
 *   2. Enables STM32L4 hardware Clock Recovery System (CRS) to lock crystal-less HSI48
 *      to the host PC's 1 kHz USB SOF frames within +/-0.05%.
 *   3. Zero-jumper re-entry into ST's Factory ROM USB DFU Bootloader (0x1FFF0000 / 0483:df11):
 *      - Automatically via USB vendor command 0x80 "DFU!" (scripts/stm32_enter_dfu.py), OR
 *      - By holding SW_1 (PA3) LOW for >= 500 ms while plugging in USB.
 *   4. Hardware SPI1 Slave responder on SPI_A (PA15/PB3/PB4/PB5) + PB7 (STM32_INT).
 *   5. Fail-safe battery STOP2 sleep (~1.1 uA) when USB is unplugged (PA0 VBUS_3VSAFE == 0
 *      continuously for >= 3.0 s and no active SWD session), with EXTI0 rising-edge wakeup
 *      into NVIC_SystemReset() so plugging in USB ALWAYS performs a 100% fresh cold boot of
 *      80 MHz PLL + HSI48/CRS + CMSIS-DAP + SW_1 ROM DFU escape hatch.
 */

#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/usb/usbd.h>
#include <zephyr/usb/bos.h>

#include <cmsis_core.h>
#include <stm32_ll_bus.h>
#include <stm32_ll_cortex.h>
#include <stm32_ll_crs.h>
#include <stm32_ll_exti.h>
#include <stm32_ll_gpio.h>
#include <stm32_ll_pwr.h>
#include <stm32_ll_rcc.h>
#include <stm32_ll_spi.h>
#include <stm32_ll_system.h>

#include <spi_bridge_proto.h>

#include "cmsis_dap_v2.h"
#include "msosv2.h"
#include "webusb.h"

/* =========================================================================
 * Compile-time Pin Verification against rev13 Schematic
 * ========================================================================= */
#define USER_NODE DT_PATH(zephyr_user)

BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(button1), gpios) == 3, "SW_1 must be PA3");
BUILD_ASSERT(DT_GPIO_PIN(USER_NODE, vbus_detect_gpios) == 0, "VBUS_3VSAFE must be PA0");
BUILD_ASSERT(DT_GPIO_PIN(USER_NODE, nrf_int_gpios) == 7, "STM32_INT must be PB7");
BUILD_ASSERT(DT_GPIO_PIN(USER_NODE, spi_nss_gpios) == 15, "SPI_A_CS_STM32 must be PA15");

/* Continuous VBUS==0 debounce window before entering STOP2 battery sleep (3.0 s @ 2 ms/tick) */
#define VBUS_ABSENT_SLEEP_TICKS 1500U

/* =========================================================================
 * 1. Early Reset Hook: Clean Jump to ST Factory ROM USB DFU (0x1FFF0000)
 * =========================================================================
 * Runs via CONFIG_SOC_RESET_HOOK=y right at the start of reset.S — BEFORE
 * z_bss_zero(), BEFORE z_arm_mpu_init() (which marks 0x1FFF0000 XN!), and
 * BEFORE SCB->VTOR relocation.
 *
 * Uses the top 8 bytes of hardware SRAM2 (0x10003FF8..0x10003FFF), which is
 * retained across NVIC_SystemReset() and completely outside Zephyr's SRAM1 .bss.
 */
#define DFU_MAGIC_WORD_0    0xB007DF01UL
#define DFU_MAGIC_WORD_1    0x53573133UL /* "SW13" */
#define DFU_SRAM2_MAGIC_PTR ((volatile uint32_t *)0x10003FF8UL)
#define STM32L4_SYSMEM_BASE 0x1FFF0000UL

static void __NO_RETURN jump_to_stm32_rom_dfu(void)
{
	__disable_irq();

	/* Ensure MPU is off and VTOR points to remapped System Memory (0x00000000) */
	MPU->CTRL = 0U;
	SysTick->CTRL = 0U;
	SysTick->LOAD = 0U;
	SysTick->VAL  = 0U;

	LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_SYSCFG);
	LL_SYSCFG_SetRemapMemory(LL_SYSCFG_REMAP_SYSTEMFLASH);
	SCB->VTOR = 0x00000000UL;
	__DSB();
	__ISB();

	uint32_t rom_msp = *(const volatile uint32_t *)(STM32L4_SYSMEM_BASE + 0x00UL);
	uint32_t rom_rst = *(const volatile uint32_t *)(STM32L4_SYSMEM_BASE + 0x04UL);

	__set_MSP(rom_msp);
	((void (*)(void))rom_rst)();
	CODE_UNREACHABLE;
}

void soc_reset_hook(void)
{
	/* Case A: Software-requested DFU reboot via USB vendor command 0x80 "DFU!" */
	if (DFU_SRAM2_MAGIC_PTR[0] == DFU_MAGIC_WORD_0 &&
	    DFU_SRAM2_MAGIC_PTR[1] == DFU_MAGIC_WORD_1) {
		DFU_SRAM2_MAGIC_PTR[0] = 0U;
		DFU_SRAM2_MAGIC_PTR[1] = 0U;
		jump_to_stm32_rom_dfu();
	}

	/*
	 * Case B: Hardware escape hatch — SW_1 (PA3) held LOW continuously for ~500 ms
	 * during cold plug-in (runs at reset 4 MHz MSI before PLL/MPU/USB init, and also
	 * works identically when waking from STOP2 via NVIC_SystemReset()!).
	 */
	LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);
	LL_GPIO_SetPinPull(GPIOA, LL_GPIO_PIN_3, LL_GPIO_PULL_UP);
	LL_GPIO_SetPinMode(GPIOA, LL_GPIO_PIN_3, LL_GPIO_MODE_INPUT);

	for (volatile uint32_t settle = 0U; settle < 4000U; settle++) {
		__NOP();
	}

	if ((GPIOA->IDR & LL_GPIO_PIN_3) == 0U) {
		bool held_low = true;

		for (volatile uint32_t i = 0U; i < 400000U; i++) {
			if ((GPIOA->IDR & LL_GPIO_PIN_3) != 0U) {
				held_low = false;
				break;
			}
		}
		if (held_low) {
			jump_to_stm32_rom_dfu();
		}
	}
}

static struct usbd_context sw_usbd;

static void dfu_reboot_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);

	/* Cleanly detach from USB bus (pull PA12 D+ LOW for 25 ms) so host re-enumerates */
	(void)usbd_disable(&sw_usbd);
	LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);
	GPIOA->BRR = LL_GPIO_PIN_12;
	LL_GPIO_SetPinOutputType(GPIOA, LL_GPIO_PIN_12, LL_GPIO_OUTPUT_PUSHPULL);
	LL_GPIO_SetPinMode(GPIOA, LL_GPIO_PIN_12, LL_GPIO_MODE_OUTPUT);
	k_msleep(25);

	DFU_SRAM2_MAGIC_PTR[0] = DFU_MAGIC_WORD_0;
	DFU_SRAM2_MAGIC_PTR[1] = DFU_MAGIC_WORD_1;
	__DSB();
	NVIC_SystemReset();
}

static K_WORK_DELAYABLE_DEFINE(dfu_reboot_work, dfu_reboot_work_handler);

void smartwatch_request_rom_dfu_reboot(void)
{
	/* Delay 25 ms so the CMSIS-DAP USB IN response packet completes cleanly first */
	(void)k_work_schedule(&dfu_reboot_work, K_MSEC(25));
}

/* =========================================================================
 * 2. USB 2.0 Full-Speed Device Definition (CMSIS-DAP v2: 0d28:0204)
 * ========================================================================= */
#define SMARTWATCH_DAP_VID 0x0d28U
#define SMARTWATCH_DAP_PID 0x0204U

USBD_DEVICE_DEFINE(sw_usbd,
		   DEVICE_DT_GET(DT_NODELABEL(zephyr_udc0)),
		   SMARTWATCH_DAP_VID, SMARTWATCH_DAP_PID);

USBD_DESC_LANG_DEFINE(sw_lang);
USBD_DESC_MANUFACTURER_DEFINE(sw_mfr, "SmartWatch");
USBD_DESC_PRODUCT_DEFINE(sw_product, "SmartWatch CMSIS-DAP");
USBD_DESC_SERIAL_NUMBER_DEFINE(sw_sn);
USBD_DESC_CONFIG_DEFINE(sw_fs_cfg_desc, "CMSIS-DAP v2 FS");

/* 100 mA max bus power (50 * 2 mA) */
USBD_CONFIGURATION_DEFINE(sw_fs_config, 0, 50, &sw_fs_cfg_desc);

static const struct usb_bos_capability_lpm sw_bos_cap_lpm = {
	.bLength = sizeof(struct usb_bos_capability_lpm),
	.bDescriptorType = USB_DESC_DEVICE_CAPABILITY,
	.bDevCapabilityType = USB_BOS_CAPABILITY_EXTENSION,
	.bmAttributes = 0UL,
};

USBD_DESC_BOS_DEFINE(sw_bos_usbext, sizeof(sw_bos_cap_lpm), &sw_bos_cap_lpm);

static volatile bool usb_is_configured;
static bool usb_stack_started;

static void sw_usbd_msg_cb(struct usbd_context *const ctx, const struct usbd_msg *const msg)
{
	ARG_UNUSED(ctx);
	if (msg->type == USBD_MSG_CONFIGURATION) {
		usb_is_configured = (msg->status > 0);
	} else if (msg->type == USBD_MSG_RESET || msg->type == USBD_MSG_SUSPEND) {
		usb_is_configured = false;
	}
}

static void enable_stm32_usb_crs(void)
{
	/*
	 * CRITICAL ON REV13: U2 (STM32L432KBU6) has no external HSE/LSE crystal.
	 * Enable the hardware Clock Recovery System (CRS) to automatically trim
	 * HSI48 (48 MHz) against the USB host's 1 kHz Start-Of-Frame (SOF) pulses.
	 */
	LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_CRS);
	LL_CRS_SetSyncDivider(LL_CRS_SYNC_DIV_1);
	LL_CRS_SetSyncPolarity(LL_CRS_SYNC_POLARITY_RISING);
	LL_CRS_SetSyncSignalSource(LL_CRS_SYNC_SOURCE_USB);
	LL_CRS_EnableAutoTrimming();
	LL_CRS_EnableFreqErrorCounter();
}

static int setup_and_enable_usb(void)
{
	int err;

	enable_stm32_usb_crs();

	err = usbd_add_descriptor(&sw_usbd, &sw_lang);
	if (err) {
		return err;
	}
	err = usbd_add_descriptor(&sw_usbd, &sw_mfr);
	if (err) {
		return err;
	}
	err = usbd_add_descriptor(&sw_usbd, &sw_product);
	if (err) {
		return err;
	}
	err = usbd_add_descriptor(&sw_usbd, &sw_sn);
	if (err) {
		return err;
	}

	err = usbd_add_configuration(&sw_usbd, USBD_SPEED_FS, &sw_fs_config);
	if (err) {
		return err;
	}

	err = usbd_register_all_classes(&sw_usbd, USBD_SPEED_FS, 1, NULL);
	if (err) {
		return err;
	}

	/* Vendor-specific interface descriptor carries class codes (0,0,0 at device level) */
	usbd_device_set_code_triple(&sw_usbd, USBD_SPEED_FS, 0, 0, 0);

	/* bcdUSB = 2.01 enables host querying of BOS (MS OS 2.0 WinUSB + WebUSB) */
	(void)usbd_device_set_bcd_usb(&sw_usbd, USBD_SPEED_FS, 0x0201);
	err = usbd_add_descriptor(&sw_usbd, &sw_bos_usbext);
	if (err) {
		return err;
	}
	err = usbd_add_descriptor(&sw_usbd, &bos_vreq_msosv2);
	if (err) {
		return err;
	}
	err = usbd_add_descriptor(&sw_usbd, &bos_vreq_webusb);
	if (err) {
		return err;
	}

	(void)usbd_msg_register_cb(&sw_usbd, sw_usbd_msg_cb);

	err = usbd_init(&sw_usbd);
	if (err) {
		return err;
	}

	err = usbd_enable(&sw_usbd);
	if (err == 0) {
		usb_stack_started = true;
	}
	return err;
}

/* =========================================================================
 * 3. Inter-MCU SPI_A Slave Responder (PA15/PB3/PB4/PB5) + PB7 (STM32_INT)
 * ========================================================================= */
static const struct gpio_dt_spec vbus_gpio = GPIO_DT_SPEC_GET(USER_NODE, vbus_detect_gpios);
static const struct gpio_dt_spec nrf_int_gpio = GPIO_DT_SPEC_GET(USER_NODE, nrf_int_gpios);
static const struct gpio_dt_spec sw1_gpio = GPIO_DT_SPEC_GET(DT_NODELABEL(button1), gpios);

static uint8_t spi_tx_seq;

/* Bounded-timeout pre-flash checkpoint synchronization (usbd_thread <-> main loop) */
static K_SEM_DEFINE(prep_done_sem, 0, 1);
static atomic_t prep_flash_req; /* 0 = idle, 1 = requested, 2 = active waiting for ACK */
static bool prep_flash_active;
static int64_t last_prep_ms = -10000LL;

void smartwatch_dap_pre_flash_checkpoint(uint32_t timeout_ms)
{
	int64_t now = k_uptime_get();

	/* Cooldown ignores back-to-back DAP_Connect bursts during probe discovery (< 2 s) */
	if ((now - last_prep_ms) < 2000LL) {
		return;
	}
	last_prep_ms = now;

	k_sem_reset(&prep_done_sem);
	atomic_set(&prep_flash_req, 1);

	/* Hold DAP_Connect response until U1 sends SPI_A ACK (~25-50 ms) or timeout expires */
	(void)k_sem_take(&prep_done_sem, K_MSEC(timeout_ms));

	/* Guarantee PREP_FLASH clears even if U1 was blank/crashed and timed out */
	atomic_set(&prep_flash_req, 0);
}

static uint8_t build_spi_status_byte(void)
{
	uint8_t status = (uint8_t)((spi_tx_seq << SPI_BRIDGE_STATUS_SEQ_SHIFT) &
				   SPI_BRIDGE_STATUS_SEQ_MASK);

	if (gpio_pin_get_dt(&vbus_gpio) > 0) {
		status |= SPI_BRIDGE_STATUS_VBUS;
	}
	if (gpio_pin_get_dt(&sw1_gpio) > 0) {
		status |= SPI_BRIDGE_STATUS_SW1_HELD;
	}
	if (usb_is_configured) {
		status |= SPI_BRIDGE_STATUS_USB_CFG;
	}
	if (smartwatch_dap_is_connected()) {
		status |= SPI_BRIDGE_STATUS_DAP_CONN;
	}
	if (prep_flash_active) {
		status |= SPI_BRIDGE_STATUS_PREP_FLASH;
	}
	return status;
}

static void spi1_slave_arm_fifo(void)
{
	/* Pulse APB2 SPI1 reset to guarantee 100% clean bit/byte alignment on every CS frame */
	LL_APB2_GRP1_ForceReset(LL_APB2_GRP1_PERIPH_SPI1);
	LL_APB2_GRP1_ReleaseReset(LL_APB2_GRP1_PERIPH_SPI1);

	LL_SPI_SetTransferDirection(SPI1, LL_SPI_FULL_DUPLEX);
	LL_SPI_SetMode(SPI1, LL_SPI_MODE_SLAVE);
	LL_SPI_SetDataWidth(SPI1, LL_SPI_DATAWIDTH_8BIT);
	LL_SPI_SetClockPolarity(SPI1, LL_SPI_POLARITY_LOW);
	LL_SPI_SetClockPhase(SPI1, LL_SPI_PHASE_1EDGE);
	LL_SPI_SetNSSMode(SPI1, LL_SPI_NSS_HARD_INPUT);
	LL_SPI_SetTransferBitOrder(SPI1, LL_SPI_MSB_FIRST);
	LL_SPI_SetRxFIFOThreshold(SPI1, LL_SPI_RX_FIFO_TH_QUARTER);

	/* Pre-load 4-byte TXFIFO so byte 0 clocks out immediately on the first SCK edge */
	uint8_t status = build_spi_status_byte();

	LL_SPI_TransmitData8(SPI1, SPI_BRIDGE_SLAVE_MAGIC0);
	LL_SPI_TransmitData8(SPI1, SPI_BRIDGE_SLAVE_MAGIC1);
	LL_SPI_TransmitData8(SPI1, SPI_BRIDGE_SLAVE_MAGIC2);
	LL_SPI_TransmitData8(SPI1, status);

	LL_SPI_Enable(SPI1);
}

static void spi1_slave_hw_init(void)
{
	LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);
	LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOB);
	LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_SPI1);

	/* PA15: SPI1_NSS (AF5, Pull-Up so CS stays de-asserted while U1 is in reset/flashing) */
	LL_GPIO_SetPinPull(GPIOA, LL_GPIO_PIN_15, LL_GPIO_PULL_UP);
	LL_GPIO_SetPinSpeed(GPIOA, LL_GPIO_PIN_15, LL_GPIO_SPEED_FREQ_VERY_HIGH);
	LL_GPIO_SetAFPin_8_15(GPIOA, LL_GPIO_PIN_15, LL_GPIO_AF_5);
	LL_GPIO_SetPinMode(GPIOA, LL_GPIO_PIN_15, LL_GPIO_MODE_ALTERNATE);

	/* PB3: SPI1_SCK (AF5, Pull-Down for Mode 0 idle low) */
	LL_GPIO_SetPinPull(GPIOB, LL_GPIO_PIN_3, LL_GPIO_PULL_DOWN);
	LL_GPIO_SetPinSpeed(GPIOB, LL_GPIO_PIN_3, LL_GPIO_SPEED_FREQ_VERY_HIGH);
	LL_GPIO_SetAFPin_0_7(GPIOB, LL_GPIO_PIN_3, LL_GPIO_AF_5);
	LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_3, LL_GPIO_MODE_ALTERNATE);

	/* PB4: SPI1_MISO (AF5, Push-Pull; hardware tri-states MISO automatically when NSS=1) */
	LL_GPIO_SetPinOutputType(GPIOB, LL_GPIO_PIN_4, LL_GPIO_OUTPUT_PUSHPULL);
	LL_GPIO_SetPinPull(GPIOB, LL_GPIO_PIN_4, LL_GPIO_PULL_NO);
	LL_GPIO_SetPinSpeed(GPIOB, LL_GPIO_PIN_4, LL_GPIO_SPEED_FREQ_VERY_HIGH);
	LL_GPIO_SetAFPin_0_7(GPIOB, LL_GPIO_PIN_4, LL_GPIO_AF_5);
	LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_4, LL_GPIO_MODE_ALTERNATE);

	/* PB5: SPI1_MOSI (AF5, Pull-Down) */
	LL_GPIO_SetPinPull(GPIOB, LL_GPIO_PIN_5, LL_GPIO_PULL_DOWN);
	LL_GPIO_SetPinSpeed(GPIOB, LL_GPIO_PIN_5, LL_GPIO_SPEED_FREQ_VERY_HIGH);
	LL_GPIO_SetAFPin_0_7(GPIOB, LL_GPIO_PIN_5, LL_GPIO_AF_5);
	LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_5, LL_GPIO_MODE_ALTERNATE);

	spi1_slave_arm_fifo();
}

static void spi1_slave_hw_off_for_sleep(void)
{
	LL_SPI_Disable(SPI1);
	LL_APB2_GRP1_DisableClock(LL_APB2_GRP1_PERIPH_SPI1);

	/* Place SPI_A lines in zero-leakage Analog High-Z while U2 sleeps in STOP2 */
	LL_GPIO_SetPinPull(GPIOA, LL_GPIO_PIN_15, LL_GPIO_PULL_NO);
	LL_GPIO_SetPinMode(GPIOA, LL_GPIO_PIN_15, LL_GPIO_MODE_ANALOG);

	LL_GPIO_SetPinPull(GPIOB, LL_GPIO_PIN_3, LL_GPIO_PULL_NO);
	LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_3, LL_GPIO_MODE_ANALOG);

	LL_GPIO_SetPinPull(GPIOB, LL_GPIO_PIN_4, LL_GPIO_PULL_NO);
	LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_4, LL_GPIO_MODE_ANALOG);

	LL_GPIO_SetPinPull(GPIOB, LL_GPIO_PIN_5, LL_GPIO_PULL_NO);
	LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_5, LL_GPIO_MODE_ANALOG);
}

static void spi1_slave_poll_service(void)
{
	/* Only service RXFIFO once NSS (PA15) has returned HIGH (frame complete) */
	if ((GPIOA->IDR & LL_GPIO_PIN_15) == 0U) {
		return;
	}
	if (LL_SPI_GetRxFIFOLevel(SPI1) == LL_SPI_RX_FIFO_EMPTY) {
		return;
	}

	uint8_t rx[SPI_BRIDGE_FRAME_LEN] = {0};
	size_t n = 0U;

	while (LL_SPI_GetRxFIFOLevel(SPI1) != LL_SPI_RX_FIFO_EMPTY && n < sizeof(rx)) {
		rx[n++] = LL_SPI_ReceiveData8(SPI1);
	}
	while (LL_SPI_GetRxFIFOLevel(SPI1) != LL_SPI_RX_FIFO_EMPTY) {
		(void)LL_SPI_ReceiveData8(SPI1);
	}

	/* Check if U1 ACKed pre-flash checkpoint BEFORE re-arming TXFIFO so PREP_FLASH clears */
	if (n >= SPI_BRIDGE_FRAME_LEN &&
	    rx[0] == SPI_BRIDGE_CMD_MAGIC0 &&
	    rx[1] == SPI_BRIDGE_CMD_ACK_1 &&
	    rx[2] == SPI_BRIDGE_CMD_ACK_2 &&
	    rx[3] == SPI_BRIDGE_CMD_ACK_3) {
		prep_flash_active = false;
		atomic_set(&prep_flash_req, 0);
		k_sem_give(&prep_done_sem);
	}

	spi_tx_seq++;
	spi1_slave_arm_fifo();

	/* Check if U1 requested a PB7 -> P1.15 interrupt line verification pulse */
	if (n >= SPI_BRIDGE_FRAME_LEN &&
	    rx[0] == SPI_BRIDGE_CMD_MAGIC0 &&
	    rx[1] == SPI_BRIDGE_CMD_INT_1 &&
	    rx[2] == SPI_BRIDGE_CMD_INT_2 &&
	    rx[3] == SPI_BRIDGE_CMD_INT_3) {
		gpio_pin_set_dt(&nrf_int_gpio, 1);
		k_msleep(12);
		gpio_pin_set_dt(&nrf_int_gpio, 0);
	}
}

/* =========================================================================
 * 4. Fail-Safe Battery STOP2 Sleep (~1.1 uA) + EXTI0 -> NVIC_SystemReset()
 * =========================================================================
 * Entered ONLY when PA0 (VBUS_3VSAFE) has been continuously 0V for >= 3.0 s
 * AND no SWD session is active.
 *
 * Wakeup guarantee:
 *   - PA0 is wired to 5V VBUS via R5=100k / R4=150k (0.00V unplugged, 3.00V plugged in).
 *   - EXTI Line 0 rising-edge trigger is the ONLY NVIC interrupt left enabled, with
 *     PRIMASK=1 and SysTick halted.
 *   - The instant USB is plugged in (PA0 rises -> EXTI0 pending), __WFI() wakes the
 *     Cortex-M4 core from STOP2 and immediately executes NVIC_SystemReset(), giving a
 *     100% clean cold boot of 80 MHz PLL + HSI48/CRS + CMSIS-DAP + SW_1 DFU hook!
 */
static void __NO_RETURN enter_battery_stop2_until_vbus(void)
{
	/* 1. Isolate SWD (PA1/PA2/PB6 Analog High-Z), SPI1, and USB transceiver */
	smartwatch_swd_hw_off();
	if (usb_stack_started) {
		(void)usbd_disable(&sw_usbd);
		usb_stack_started = false;
	}
	usb_is_configured = false;
	gpio_pin_set_dt(&nrf_int_gpio, 0);
	spi1_slave_hw_off_for_sleep();

	LL_CRS_DisableFreqErrorCounter();
	LL_CRS_DisableAutoTrimming();
	LL_APB1_GRP1_DisableClock(LL_APB1_GRP1_PERIPH_CRS);
	LL_RCC_HSI48_Disable();

	/* Remove internal pull-up on PA3 (SW_1) during sleep; U1 P0.04 owns SW_1 pull-up */
	LL_GPIO_SetPinPull(GPIOA, LL_GPIO_PIN_3, LL_GPIO_PULL_NO);
	LL_GPIO_SetPinMode(GPIOA, LL_GPIO_PIN_3, LL_GPIO_MODE_ANALOG);

	/* Ensure PA0 (VBUS_3VSAFE) stays digital CMOS input (external 150k R4 pulls to GND) */
	LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);
	LL_GPIO_SetPinPull(GPIOA, LL_GPIO_PIN_0, LL_GPIO_PULL_NO);
	LL_GPIO_SetPinMode(GPIOA, LL_GPIO_PIN_0, LL_GPIO_MODE_INPUT);

	__disable_irq();

	/* If VBUS was plugged in while tearing down peripherals, reboot into USB mode now */
	if ((GPIOA->IDR & LL_GPIO_PIN_0) != 0U) {
		NVIC_SystemReset();
	}

	/* 2. Stop SysTick and clear all other NVIC lines so ONLY EXTI0 can wake __WFI() */
	SysTick->CTRL = 0U;
	SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;
	for (uint32_t i = 0U; i < 8U; i++) {
		NVIC->ICER[i] = 0xFFFFFFFFUL;
		NVIC->ICPR[i] = 0xFFFFFFFFUL;
	}

	/* 3. Route PA0 -> EXTI0 rising-edge interrupt wakeup */
	LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_SYSCFG);
	LL_SYSCFG_SetEXTISource(LL_SYSCFG_EXTI_PORTA, LL_SYSCFG_EXTI_LINE0);
	LL_EXTI_DisableFallingTrig_0_31(LL_EXTI_LINE_0);
	LL_EXTI_EnableRisingTrig_0_31(LL_EXTI_LINE_0);
	LL_EXTI_ClearFlag_0_31(LL_EXTI_LINE_0);
	LL_EXTI_EnableIT_0_31(LL_EXTI_LINE_0);
	NVIC_ClearPendingIRQ(EXTI0_IRQn);
	NVIC_EnableIRQ(EXTI0_IRQn);

	/* 4. Configure STM32L4 STOP2 (~1.1 uA, full SRAM retention, fast MSI wake) */
	LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_PWR);
	LL_DBGMCU_DisableDBGStopMode();
	LL_RCC_SetClkAfterWakeFromStop(LL_RCC_STOP_WAKEUPCLOCK_MSI);
	LL_PWR_ClearFlag_WU();
	LL_PWR_SetPowerMode(LL_PWR_MODE_STOP2);
	LL_LPM_EnableDeepSleep();
	__DSB();
	__ISB();

	/* 5. Race-free sleep loop: wake immediately on PA0 HIGH or EXTI0 rising edge */
	while ((GPIOA->IDR & LL_GPIO_PIN_0) == 0U &&
	       !LL_EXTI_IsActiveFlag_0_31(LL_EXTI_LINE_0)) {
		__WFI();
		__ISB();
	}

	/* 6. Cold-reboot into fresh 80 MHz PLL + HSI48/CRS + CMSIS-DAP enumeration! */
	NVIC_SystemReset();
	CODE_UNREACHABLE;
}

/* =========================================================================
 * Main Entry
 * ========================================================================= */
int main(void)
{
	(void)gpio_pin_configure_dt(&vbus_gpio, GPIO_INPUT);
	(void)gpio_pin_configure_dt(&sw1_gpio, GPIO_INPUT);
	(void)gpio_pin_configure_dt(&nrf_int_gpio, GPIO_OUTPUT_INACTIVE);

	smartwatch_swd_hw_init();
	spi1_slave_hw_init();

	bool boot_vbus = (gpio_pin_get_dt(&vbus_gpio) > 0);

	if (boot_vbus) {
		(void)setup_and_enable_usb();
		/* Brief 5 ms pulse on PB7 -> U1 P1.15 to notify nRF54L15 of USB dock wake */
		gpio_pin_set_dt(&nrf_int_gpio, 1);
		k_msleep(5);
		gpio_pin_set_dt(&nrf_int_gpio, 0);
	}

	uint32_t status_refresh_ticks = 0U;
	uint32_t vbus_absent_ticks = 0U;

	while (1) {
		bool vbus_now = (gpio_pin_get_dt(&vbus_gpio) > 0);

		if (vbus_now) {
			vbus_absent_ticks = 0U;
			if (!usb_stack_started) {
				(void)setup_and_enable_usb();
			}
		} else if (smartwatch_dap_is_connected()) {
			/* Never interrupt an active SWD programming/debug session */
			vbus_absent_ticks = 0U;
		} else {
			if (++vbus_absent_ticks >= VBUS_ABSENT_SLEEP_TICKS) {
				enter_battery_stop2_until_vbus();
			}
		}

		/* Service pre-flash checkpoint request from usbd_thread (owns SPI1 + PB7 safely) */
		if (atomic_cas(&prep_flash_req, 1, 2)) {
			prep_flash_active = true;
			/* Avoid resetting SPI1 if U1 happens to have NSS (PA15) LOW right now */
			for (uint32_t wait_us = 0U; wait_us < 1000U; wait_us += 50U) {
				if ((GPIOA->IDR & LL_GPIO_PIN_15) != 0U) {
					break;
				}
				k_busy_wait(50U);
			}
			spi1_slave_arm_fifo();
			/* Short 250 us rising-edge pulse on PB7 -> U1 P1.15 (keeps RXFIFO fast) */
			gpio_pin_set_dt(&nrf_int_gpio, 1);
			k_busy_wait(250U);
			gpio_pin_set_dt(&nrf_int_gpio, 0);
		} else if (prep_flash_active && atomic_get(&prep_flash_req) == 0) {
			/* Bounded timeout expired in usbd_thread -> clear PREP_FLASH cleanly */
			prep_flash_active = false;
			if ((GPIOA->IDR & LL_GPIO_PIN_15) != 0U &&
			    LL_SPI_GetRxFIFOLevel(SPI1) == LL_SPI_RX_FIFO_EMPTY) {
				spi1_slave_arm_fifo();
			}
		}

		spi1_slave_poll_service();

		/* Periodically refresh idle SPI TXFIFO status byte when CS is inactive */
		if (++status_refresh_ticks >= 250U) {
			status_refresh_ticks = 0U;
			if ((GPIOA->IDR & LL_GPIO_PIN_15) != 0U &&
			    LL_SPI_GetRxFIFOLevel(SPI1) == LL_SPI_RX_FIFO_EMPTY) {
				spi1_slave_arm_fifo();
			}
		}

		k_msleep(prep_flash_active ? 1 : 2);
	}

	return 0;
}
