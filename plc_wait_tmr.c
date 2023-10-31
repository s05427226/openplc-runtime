/*
 * Copyright Nucleron R&D LLC 2016
 *
 * This file is licensed under the terms of YAPL,
 * see License.txt for details.
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/time.h>

#include <plc_config.h>
#include <plc_iom.h>
#include <plc_rtc.h>
#include <plc_wait_tmr.h>


#define CLOCKID CLOCK_REALTIME

volatile uint32_t plc_sys_timer = 0;
volatile uint32_t plc_wait_cnt = 0;

void PLC_WAIT_TMR_ISR(void *args)
{
    _plc_rtc_poll();

    plc_sys_timer++;
    plc_iom_tick();
}

void plc_wait_tmr_init(void)
{

}
