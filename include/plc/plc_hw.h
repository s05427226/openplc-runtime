#ifndef _PLC_HW_H_
#define _PLC_HW_H_

#include <stdbool.h>
#include <stdint.h>

/*
 * Board level hardware services (jumpers, bootloader entry, legacy discrete
 * IO accessors). The implementation lives in bsp/<board>/plc_hw.c.
 */

#define PLC_INPUT_MEMORY_SIZE	128
#define PLC_OUTPUT_MEMORY_SIZE	128

void plc_jmpr_init(void);
bool plc_dbg_jmpr_get(void);
bool plc_rst_jmpr_get(void);

void plc_boot_init(void);
void plc_boot_mode_enter(void);

bool plc_get_din(uint32_t i);

bool plc_get_dout(uint32_t i);
void plc_set_dout(uint32_t i, bool val);

uint32_t plc_get_ain(uint32_t i);
void plc_set_aout(uint32_t i, uint32_t val);

#endif /* _PLC_HW_H_ */
