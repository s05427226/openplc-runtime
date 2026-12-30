#ifndef IB_RANGES_H
#define IB_RANGES_H

#include <plc/ib/ib_msg.h>
#include <string.h>

/* IO_RANGES v1, all fields in bytes. Each packet describes both maps, so
 * retries, restarts and a changed table need no cached state on the slave.
 * [I count | reply bit, Q count, Q capacity or 0, I pairs, Q pairs, data]
 * Pairs are (offset, length), ordered and disjoint. Data is Q in the
 * request, I in the response. Never split a snapshot across PLCIB packets. */
#define IB_RANGE_MAX 8u
#define IB_RANGE_REPLY 0x80u
#define IB_RANGE_HEADER 3u

#if IB_RANGE_HEADER + 4 * IB_RANGE_MAX + IB_IO_IMAGE_DATA_MAX > IB_PAYLOAD_MAX
#error "Both range lists and one whole image must fit in a packet"
#endif

typedef struct {
    uint8_t count;
    uint8_t pairs[2 * IB_RANGE_MAX];
} ib_ranges_t;

/* Validate the entire list before using any offsets. */
static inline int ib_ranges_size(const uint8_t *pairs, unsigned count, unsigned capacity)
{
    unsigned end = 0, size = 0;
    for (unsigned i = 0; i < count; ++i, pairs += 2) {
        if (!pairs[1] || pairs[0] < end)
            return IB_EFMT;
        end = pairs[0] + pairs[1];
        if (end > capacity)
            return IB_EFMT;
        size += pairs[1];
    }
    return (int)size;
}

static inline unsigned ib_ranges_gather(uint8_t *dst, const uint8_t *image,
                                        const uint8_t *pairs, unsigned count)
{
    unsigned pos = 0;
    for (unsigned i = 0; i < count; ++i, pairs += 2) {
        memcpy(dst + pos, image + pairs[0], pairs[1]);
        pos += pairs[1];
    }
    return pos;
}

static inline void ib_ranges_scatter(uint8_t *image, unsigned capacity,
                                     const uint8_t *src, const uint8_t *pairs, unsigned count)
{
    /* A published image replaces the old one, including zeros in gaps. */
    memset(image, 0, capacity);
    for (unsigned i = 0; i < count; ++i, pairs += 2) {
        memcpy(image + pairs[0], src, pairs[1]);
        src += pairs[1];
    }
}

static inline unsigned ib_ranges_header_size(const uint8_t *header)
{
    return IB_RANGE_HEADER + 2u * (header[0] + header[1]);
}

#endif
