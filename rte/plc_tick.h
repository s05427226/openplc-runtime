/*
 * Copyright (c) 2006-2021, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2022-04-03     s0542       the first version
 */
#ifndef APPLICATIONS_PLC_TICK_H_
#define APPLICATIONS_PLC_TICK_H_

#include <stdbool.h>
#include <stdint.h>

extern volatile bool plc_tick_flag;
extern uint64_t plc_tick_time;

void plc_tick_setup(unsigned long long tick_next, unsigned long long tick_period);

#endif /* APPLICATIONS_PLC_TICK_H_ */
