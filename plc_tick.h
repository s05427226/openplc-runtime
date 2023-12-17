#ifndef _PLC_TICK_H_
#define _PLC_TICK_H_

#include <stdbool.h>
#include <stdint.h>

extern volatile bool plc_tick_flag;
extern uint64_t plc_tick_time;

void plc_tick_setup(unsigned long long tick_next, unsigned long long tick_period);

#endif /* _PLC_TICK_H_ */
