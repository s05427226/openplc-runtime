#ifndef _PLC_WAIT_TMR_H_
#define _PLC_WAIT_TMR_H_

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

unsigned long long get_system_milliseconds();

#define PLC_TIMER(t) (get_system_milliseconds() - t)
#define PLC_CLEAR_TIMER(t) (t = get_system_milliseconds())

#endif /* _PLC_WAIT_TMR_H_ */
