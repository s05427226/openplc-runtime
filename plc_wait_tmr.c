/*
 * Copyright Nucleron R&D LLC 2016
 *
 * This file is licensed under the terms of YAPL,
 * see License.txt for details.
 */

#include <rtthread.h>

#include <plc_config.h>
#include <plc_iom.h>
#include <plc_rtc.h>
#include <plc_wait_tmr.h>

volatile uint32_t plc_sys_timer = 0;
volatile uint32_t plc_wait_cnt  = 0;

void PLC_WAIT_TMR_ISR(void *args)
{
    _plc_rtc_poll();

    plc_sys_timer++;
    plc_iom_tick();
}

void plc_wait_tmr_init(void)
{
    rt_timer_t timer = rt_timer_create("timer1",
                                        PLC_WAIT_TMR_ISR,
                                        RT_NULL,
                                        rt_tick_from_millisecond(1),
                                        RT_TIMER_FLAG_PERIODIC | RT_TIMER_FLAG_SOFT_TIMER);
    if(timer)
        rt_timer_start(timer);
}

