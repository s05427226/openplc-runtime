#ifndef _PLC_FLASH_H_
#define _PLC_FLASH_H_

#include <stdint.h>

int plc_file_init(void);
void plc_file_deinit();

void plc_write_file(uint32_t *buffer, uint32_t len);
void plc_write_addition(uint32_t *buffer);
void plc_read_addition(uint32_t num, uint64_t *data);

void save_md5(char *md5);
void get_last_md5(char *md5);
void get_so_file(char *filename);
void get_last_so_file(char *filename);

int plc_tx_file_init(char *filename);
void plc_tx_file_deinit(int len);
void plc_write_tx_file(char *buffer, uint32_t len);

#endif
