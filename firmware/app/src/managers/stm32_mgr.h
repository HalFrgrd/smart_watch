/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Inter-MCU STM32L432 Bridge Manager (P1.15 STM32_INT IRQ + SPI_A Status Query)
 */

#ifndef SMARTWATCH_MANAGERS_STM32_MGR_H_
#define SMARTWATCH_MANAGERS_STM32_MGR_H_

#include <stdbool.h>
#include <stdint.h>

int stm32_mgr_init(void);
int stm32_mgr_poll_status(uint8_t *out_status_byte);
int stm32_mgr_send_ack(void);

#endif /* SMARTWATCH_MANAGERS_STM32_MGR_H_ */
