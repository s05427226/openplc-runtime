#ifndef _PLC_FLASH_H_
#define _PLC_FLASH_H_

#include <stdint.h>

int plc_flash_init(void);
void PLC_ERASE_FLASH(uint32_t lengthInByte);
void PLC_WRITE_FLASH(uint32_t *buffer, uint32_t len);
void PLC_WRITE_ADDITION(uint32_t *buffer);
void PLC_READ_ADDITION(uint32_t num, uint64_t *data);

#endif
