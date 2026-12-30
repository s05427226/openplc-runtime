#ifndef IB_DEADLINE_H
#define IB_DEADLINE_H

#include <plc/pal/pal_time.h>

/* Relative timeouts fit in uint32_t. Unsigned subtraction also works when
 * a deadline straddles the monotonic counter wrap. Expiry is exclusive. */
static inline uint32_t ib_remaining_at(uint64_t end, uint64_t now)
{
    uint64_t left = end - now;
    return left <= UINT32_MAX ? (uint32_t)left : 0;
}

static inline uint32_t ib_remaining(uint64_t end)
{
    return ib_remaining_at(end, pal_time_ms());
}
#endif
