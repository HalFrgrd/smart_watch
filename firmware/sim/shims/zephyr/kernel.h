/* Host simulator shim for <zephyr/kernel.h> */
#ifndef SIM_ZEPHYR_KERNEL_H_
#define SIM_ZEPHYR_KERNEL_H_

#include <stdint.h>

int64_t k_uptime_get(void);
uint32_t k_cycle_get_32(void);
uint32_t k_cyc_to_us_floor32(uint32_t cyc);

#endif /* SIM_ZEPHYR_KERNEL_H_ */
