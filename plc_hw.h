/*
 * Copyright (c) 2006-2021, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2022-04-03     s0542       the first version
 */
#ifndef APPLICATIONS_PLC_HW_H_
#define APPLICATIONS_PLC_HW_H_

#include <stdbool.h>
#include <stdint.h>

#define PLC_INPUT_MEMORY_SIZE	128
#define PLC_OUTPUT_MEMORY_SIZE	128

void plc_jmpr_init(void);
bool plc_dbg_jmpr_get(void);
bool plc_rst_jmpr_get(void);

void plc_tick_init(void);
void plc_tick_poll(void);

void plc_boot_init(void);
void plc_boot_mode_enter(void);

bool plc_get_din(uint32_t i);

bool plc_get_dout(uint32_t i);
void plc_set_dout(uint32_t i, bool val);

uint32_t plc_get_ain(uint32_t i);
void plc_set_aout(uint32_t i, uint32_t val);

#endif /* APPLICATIONS_PLC_HW_H_ */
