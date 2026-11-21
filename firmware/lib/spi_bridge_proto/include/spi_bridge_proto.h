/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Shared Inter-MCU SPI_A Wire Protocol (U1 nRF54L15 SPIM21 <-> U2 STM32L432 SPI1)
 *
 * Hardware signals on rev13 PCB:
 *   - SPI_A_CS_STM32 : U1 P1.10 -> U2 PA15 (Active LOW)
 *   - SPI_A_CLK      : U1 P1.12 -> U2 PB3  (Mode 0: CPOL=0, CPHA=0)
 *   - SPI_A_MOSI     : U1 P1.14 -> U2 PB5
 *   - SPI_A_MISO     : U1 P1.11 <- U2 PB4
 *   - STM32_INT      : U1 P1.15 <- U2 PB7  (Active HIGH wakeup / status IRQ)
 */

#ifndef SMARTWATCH_SPI_BRIDGE_PROTO_H_
#define SMARTWATCH_SPI_BRIDGE_PROTO_H_

#include <stdint.h>
#include <stdbool.h>
#include <zephyr/sys/util.h>

#define SPI_BRIDGE_FRAME_LEN          4U

/* U2 -> U1 4-byte pre-loaded status frame: [0x5A, 'S', 'T', status_byte] */
#define SPI_BRIDGE_SLAVE_MAGIC0       0x5AU
#define SPI_BRIDGE_SLAVE_MAGIC1       ((uint8_t)'S')
#define SPI_BRIDGE_SLAVE_MAGIC2       ((uint8_t)'T')

/* status_byte bit definitions */
#define SPI_BRIDGE_STATUS_VBUS        BIT(0) /* PA0 (VBUS_3VSAFE) == HIGH */
#define SPI_BRIDGE_STATUS_SW1_HELD    BIT(1) /* SW_1 (PA3) held LOW */
#define SPI_BRIDGE_STATUS_USB_CFG     BIT(2) /* Host PC USB enumerated/configured */
#define SPI_BRIDGE_STATUS_DAP_CONN    BIT(3) /* Active SWD CMSIS-DAP debug session */
#define SPI_BRIDGE_STATUS_PREP_FLASH  BIT(4) /* Incoming DAP_Connect: checkpoint state & send ACK */
#define SPI_BRIDGE_STATUS_SEQ_SHIFT   5U
#define SPI_BRIDGE_STATUS_SEQ_MASK    0xE0U

/* U1 -> U2 4-byte master commands */
#define SPI_BRIDGE_CMD_MAGIC0         0xA5U

/* [0xA5, 'S', 'T', 'A']: Poll U2 status without pulsing PB7 */
#define SPI_BRIDGE_CMD_POLL_1         ((uint8_t)'S')
#define SPI_BRIDGE_CMD_POLL_2         ((uint8_t)'T')
#define SPI_BRIDGE_CMD_POLL_3         ((uint8_t)'A')

/* [0xA5, 'I', 'N', 'T']: Poll U2 status AND request 12 ms HIGH pulse on PB7 (STM32_INT) */
#define SPI_BRIDGE_CMD_INT_1          ((uint8_t)'I')
#define SPI_BRIDGE_CMD_INT_2          ((uint8_t)'N')
#define SPI_BRIDGE_CMD_INT_3          ((uint8_t)'T')

/* [0xA5, 'A', 'C', 'K']: Acknowledge pre-flash checkpoint saved (releases DAP_Connect wait) */
#define SPI_BRIDGE_CMD_ACK_1          ((uint8_t)'A')
#define SPI_BRIDGE_CMD_ACK_2          ((uint8_t)'C')
#define SPI_BRIDGE_CMD_ACK_3          ((uint8_t)'K')

static inline bool spi_bridge_rx_is_valid(const uint8_t rx[SPI_BRIDGE_FRAME_LEN])
{
	return (rx[0] == SPI_BRIDGE_SLAVE_MAGIC0) &&
	       (rx[1] == SPI_BRIDGE_SLAVE_MAGIC1) &&
	       (rx[2] == SPI_BRIDGE_SLAVE_MAGIC2);
}

#endif /* SMARTWATCH_SPI_BRIDGE_PROTO_H_ */
