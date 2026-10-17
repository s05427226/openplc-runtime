#ifndef _PLC_PAL_YIELD_H_
#define _PLC_PAL_YIELD_H_

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Give up the rest of the current time slice.
 *
 * Used by polling loops that wait for a peer (the in memory CAN channel for
 * instance): yielding is much cheaper than sleeping and keeps the latency of
 * a bus exchange in the microsecond range, while a sleep would add a full
 * millisecond per poll.
 */

void pal_yield(void);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_PAL_YIELD_H_ */
