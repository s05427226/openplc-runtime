/*
 * Copyright (c) 2006-2021, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2022-04-03     s0542       the first version
 */
#ifndef APPLICATIONS_PLC_APP_DEFAULT_H_
#define APPLICATIONS_PLC_APP_DEFAULT_H_

#include <plc_abi.h>

extern const plc_app_abi_t plc_app_default;
void plc_app_default_init(void);
int LogMessage(uint8_t level, char* buf, uint32_t size);

#endif /* APPLICATIONS_PLC_APP_DEFAULT_H_ */
