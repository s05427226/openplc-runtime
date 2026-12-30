#ifndef _PLC_FLASH_H_
#define _PLC_FLASH_H_

#include <stdint.h>
#include <stdbool.h>

int plc_file_init(void);
bool plc_write_file(const void *buffer, uint32_t len);
bool plc_write_addition(const void *buffer);
void plc_file_set_id(const char id[32]);
typedef enum {
    PLC_FILE_IDLE, PLC_FILE_INCOMPLETE, PLC_FILE_ERROR,
    PLC_FILE_IDENTICAL, PLC_FILE_READY
} plc_file_result_t;
plc_file_result_t plc_file_prepare(void);
bool plc_file_stage(char filename[40]);
bool plc_file_commit(void);
void plc_file_abort(void);
void get_last_md5(char *md5);
void get_so_file(char *filename);

void plc_tx_file_begin(const char *name, uint32_t capacity, int32_t length,
                       uint32_t block_size);
void plc_tx_file_count(uint32_t blocks);
void plc_write_tx_file(uint32_t number, const void *buffer);
bool plc_tx_file_finish(void);
void plc_tx_file_abort(void);

#endif
