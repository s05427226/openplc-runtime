/*
 * Copyright (c) 2006-2021, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2022-04-03     s0542       the first version
 */
#ifndef APPLICATIONS_PLC_BACKUP_H_
#define APPLICATIONS_PLC_BACKUP_H_

/*YAPLC related functions*/
void plc_backup_init(void);
void plc_backup_reset(void);

/*Bereiz related functions: these functions are used by Beremiz generated plc_debug.c file*/
void plc_backup_invalidate(void);
void plc_backup_validate(void);
int plc_backup_check(void);
void plc_backup_remind(unsigned int offset, unsigned int count, void *p);
void plc_backup_retain(unsigned int offset, unsigned int count, void *p);

#endif /* APPLICATIONS_PLC_BACKUP_H_ */
