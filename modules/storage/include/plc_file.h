#ifndef _PLC_FLASH_H_
#define _PLC_FLASH_H_

#include <stdint.h>
#include <stdbool.h>

int plc_file_init(void);
bool plc_write_file(const void *buffer, uint32_t len);
bool plc_write_addition(const void *buffer);
void plc_file_set_id(const char id[32]);
bool plc_file_stage(char filename[40]);
bool plc_file_commit(void);
void plc_file_abort(void);
void get_last_md5(char *md5);
void get_so_file(char *filename);

int plc_tx_file_init(char *filename);
void plc_tx_file_deinit(int len);
void plc_write_tx_file(char *buffer, uint32_t len);

#endif
