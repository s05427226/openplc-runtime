#ifndef _PLC_DIO_H_
#define _PLC_DIO_H_

#include <stdbool.h>
#include <stdint.h>

#include <plc/plc_iom.h>

/*
 * Discrete I/O driver - an IOM (I/O manager) protocol implementation.
 *
 * Every driver registered in modules/io/registry/plc_iom_reg.c must expose
 * exactly the interface below (see plc/plc_iom.h).
 *
 * NOTE: the historical signatures of get/set return void, which is why they
 * are declared explicitly here instead of using PLC_IOM_METH_DECLS().
 */

extern void     plc_dio_init   (void);
extern bool     plc_dio_test_hw(void);
extern bool     plc_dio_check  (uint16_t lid);
extern void     plc_dio_begin  (uint16_t lid);
extern void     plc_dio_end    (uint16_t lid);
extern uint32_t plc_dio_sched  (uint16_t lid, uint32_t tick);
extern void     plc_dio_start  (void);
extern void     plc_dio_poll   (uint32_t tick);
extern void     plc_dio_stop   (void);
extern uint32_t plc_dio_weigth (uint16_t lid);
extern uint32_t plc_dio_get    (uint16_t lid);
extern uint32_t plc_dio_set    (uint16_t lid);

/* Not part of the IOM vtable, kept for compatibility. */
extern void     plc_dio_tick   (void);
extern bool     plc_dio_check_and_sort(void);

/* Image of the input / output / memory areas (see plc/plc_hw.h). */
extern uint8_t *g_u8_input_data;
extern uint8_t *g_u8_output_data;
extern uint8_t *g_u8_memory_data;

#endif /* _PLC_DIO_H_ */
