#ifndef _PLC_DIAG_H_
#define _PLC_DIAG_H_

#include <stdbool.h>
#include <stdint.h>

#define PLC_DIAG_ERR_HSE 0x001
#define PLC_DIAG_ERR_LSE 0x002
#define PLC_DIAG_ERR_APP_INFO 0x004  //User programm warning
#define PLC_DIAG_ERR_APP_WARN 0x008  //User programm warning

#define PLC_DIAG_ERR_OTHER_CRIT 0xFFFFFFF0 //Critical errors

#define PLC_DIAG_ERR_APP_CRIT 0x010  //User programm abort
#define PLC_DIAG_ERR_DEADLINE 0x020  //Deadline violation detected
#define PLC_DIAG_ERR_INVALID  0x040  //App code check error
#define PLC_DIAG_ERR_LOCATION 0x080  //location check efrror
#define PLC_DIAG_ERR_HW_OTHER 0x100  //Failed HW

void set_plc_diag_flags(uint32_t flags);
void clear_plc_diag_flags(uint32_t flags);
void set_plc_diag_flag(uint32_t flag, bool on);

bool is_plc_diag_flag_on(uint32_t flag);

extern void led_init(void *app);
#endif /* _PLC_DIAG_H_ */
