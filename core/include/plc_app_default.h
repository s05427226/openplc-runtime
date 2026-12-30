#ifndef _PLC_APP_DEFAULT_H_
#define _PLC_APP_DEFAULT_H_

#include <plc/plc_abi.h>

extern const plc_app_abi_t plc_app_default;
void plc_app_default_init(void);
bool plc_app_is_valid(const plc_app_abi_t *app);
void plc_app_cstartup(const plc_app_abi_t *app);

#endif /* _PLC_APP_DEFAULT_H_ */
