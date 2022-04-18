/*
 * Copyright (c) 2006-2021, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2022-04-03     s0542       the first version
 */
#ifndef APPLICATIONS_PLC_WAIT_TMR_H_
#define APPLICATIONS_PLC_WAIT_TMR_H_

extern volatile uint32_t plc_sys_timer;

void plc_wait_tmr_init(void);

#define PLC_TIMER(t) (plc_sys_timer - t)
#define PLC_CLEAR_TIMER(t) (t = plc_sys_timer)

#endif /* APPLICATIONS_PLC_WAIT_TMR_H_ */
