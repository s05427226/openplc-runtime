#ifndef _PLC_IB_TRANSPORT_H_
#define _PLC_IB_TRANSPORT_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PLCIB transport abstraction.
 *
 * A transport moves opaque bytes between two nodes. It knows nothing about
 * the packet format - that is the job of ib_bus / ib_codec. This is the seam
 * that makes the "CAN today, socket tomorrow" upgrade a backend swap:
 *
 *   can_tp      modules/ib + platform backends (ib_can_*.c)
 *   sock_tp     modules/ib_socket (future)
 *   loopback    modules/ib (host tests, PC simulation)
 */

typedef struct ib_transport ib_transport_t;

struct ib_transport
{
    const char *name;

    /* Bring the link up for the given node id. Returns IB_OK on success. */
    int (*init)(ib_transport_t *tp, uint8_t node);

    /* Send one buffer. Returns the number of bytes or a negative IB_E*. */
    int (*send)(ib_transport_t *tp, const uint8_t *buf, uint16_t len);

    /*
     * Receive one buffer. Blocks up to timeout_ms (0 = poll, 0xFFFFFFFF =
     * forever). Returns the number of bytes, 0 on timeout or a negative IB_E*.
     */
    int (*recv)(ib_transport_t *tp, uint8_t *buf, uint16_t cap, uint32_t timeout_ms);

    /* Tear the link down and release resources. */
    void (*close)(ib_transport_t *tp);

    /* Backend private state. */
    void *ctx;

    /* Optional monotonic pal_time_ms() deadlines for segmented transports.
     * Zero-initialize this structure when only using send/recv. Legacy
     * callbacks must return cooperatively. Rebuild backends with this header. */
    int (*send_until)(ib_transport_t *tp, const uint8_t *buf, uint16_t len,
                      uint64_t deadline_ms);
    int (*recv_until)(ib_transport_t *tp, uint8_t *buf, uint16_t cap,
                      uint64_t deadline_ms);
};

#ifdef __cplusplus
}
#endif

#endif /* _PLC_IB_TRANSPORT_H_ */
