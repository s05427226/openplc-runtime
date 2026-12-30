#ifndef _PLC_IB_CAN_H_
#define _PLC_IB_CAN_H_

#include <stdbool.h>
#include <stdint.h>

#include <plc/ib/ib_proto.h>
#include <plc/ib/ib_transport.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PLCIB over CAN.
 *
 * A CAN data frame carries at most 8 bytes, a PLCIB packet does not fit.
 * The link therefore uses an ISO 15765-2 (ISO-TP) style segmentation, which
 * is what every automotive and industrial CAN stack does:
 *
 *   Single Frame       0x0N                N = payload bytes (1..7)
 *   First Frame        0x1L L              12 bit total length + 6 bytes
 *   Consecutive Frame  0x2N                N = sequence 0..15 + 7 bytes
 *   Flow Control       0x30 [BS] [STmin]   CTS / WAIT / OVERFLOW
 *
 * The receiver answers a First Frame with Flow Control "continue to send",
 * carrying a block size (BS) of consecutive frames it accepts before it wants
 * to see another FC. With BS = 0 the sender would blast the whole transfer
 * without pausing, so the default is a small block.
 *
 * The CAN identifier encodes the addressing so that hardware acceptance
 * filtering works and frames are self describing on the bus:
 *
 *   29 bit id: 0x1 0 0 S S S S S D D D D D 0 0 0 0 0 0
 *               ^       ^         ^         ^
 *               |       |         |         +-- reserved (function code)
 *               |       |         +------------ destination node (5 bit)
 *               +---- source node (5 bit)
 *
 * The reserved low bits are left at 0 so that a future per message type
 * filtering can be added without breaking existing nodes.
 */

#define IB_CAN_MAX_DLC      8u
#define IB_CAN_TP_BUF_MAX  (IB_HDR_LEN + IB_PAYLOAD_MAX + IB_CRC_LEN)
#define IB_CAN_TP_INBOX    2u

/* CAN frame flags. */
#define IB_CAN_F_EFF   0x01u  /* 29 bit extended identifier             */
#define IB_CAN_F_RTR   0x02u

typedef struct
{
    uint32_t id;
    uint8_t  flags;
    uint8_t  dlc;
    uint8_t  data[IB_CAN_MAX_DLC];
} ib_can_frame_t;

/* Build a 29 bit PLCIB CAN identifier. */
#define IB_CAN_ID(src, dst)                                            \
    ((uint32_t)(0x10000000u                                            \
                | (((uint32_t)(src) & 0x1Fu) << 8)                     \
                | ((uint32_t)(dst) & 0x1Fu)))

#define IB_CAN_ID_GET_SRC(id)  (((id) >>  8) & 0x1Fu)
#define IB_CAN_ID_GET_DST(id)  ((id) & 0x1Fu)

/*
 * Raw CAN interface. One implementation per platform, following the same
 * pattern as the PAL:
 *   platform/linux/ib_can_socketcan.c     SocketCAN (incl. vcan)
 *   platform/rtthread/ib_can_rtthread.c   RT-Thread CAN device driver
 *   modules/ib/src/ib_can_loopback.c      in memory, for host tests
 */
typedef struct ib_can_if ib_can_if_t;

struct ib_can_if
{
    const char *name;

    /* Open the CAN controller. device is e.g. "can0", bitrate in bit/s. */
    int (*open)(ib_can_if_t *can, const char *device, uint32_t bitrate);

    /*
     * Return convention for send / recv (same as ib_bus_poll):
     *   1        success
     *   0        recv only: timeout
     *   < 0      error
     */
    int (*send)(ib_can_if_t *can, const ib_can_frame_t *frame);
    int (*recv)(ib_can_if_t *can, ib_can_frame_t *frame, uint32_t timeout_ms);

    void (*close)(ib_can_if_t *can);

    void *ctx;
};

/* ISO-TP segmentation state on top of a raw CAN interface. */
typedef struct
{
    ib_can_if_t *can;

    uint32_t tx_id;      /* CAN id used for outgoing frames            */
    uint32_t rx_id;      /* CAN id accepted for incoming frames        */

    /* Receiver side reassembly. */
    uint8_t  rx_buf[IB_CAN_TP_BUF_MAX];
    uint16_t rx_len;
    uint16_t rx_pos;
    uint8_t  rx_sn;
    bool     rx_active;

    /* Complete peer packets collected while this endpoint waits for FC.
     * Single owner, no allocation or callbacks from the send path. */
    struct {
        uint16_t len;
        uint8_t data[IB_CAN_TP_BUF_MAX];
    } inbox[IB_CAN_TP_INBOX];
    uint8_t head, count;

    /* Sender side segmentation. */
    uint8_t  tx_sn;
    bool     tx_active;

    /* Flow control. fc_bs_tx is the block size we advertise to the peer,
     * fc_bs_rx is the one the peer allows us to send. */
    uint8_t  fc_bs_tx;
    uint8_t  fc_bs_rx;
    uint8_t  fc_stmin;
    uint32_t fc_timeout;     /* ms to wait for the peer's flow control   */
    uint8_t  rx_block;       /* CFs received since the last FC we sent   */

    /* Statistics. */
    uint32_t tx_frames;
    uint32_t rx_frames;
    uint32_t rx_dropped;

    /* A device read can finish after its poll window due to scheduling.
     * Keep that consumed frame for the next poll without extending the wait. */
    bool pending;
    ib_can_frame_t pending_frame;
} ib_can_tp_t;

/*
 * Prepare a transport for a node talking to one peer. The 29 bit identifiers
 * are derived from the node ids with IB_CAN_ID().
 */
int ib_can_tp_init(ib_can_tp_t *tp, ib_can_if_t *can,
                   uint8_t node, uint8_t peer);

/*
 * Wrap the segmentation layer into an ib_transport_t so that it can be handed
 * to ib_bus_init() directly.
 */
int ib_can_tp_transport(ib_transport_t *tp_out, ib_can_tp_t *tp);

/* Send one buffer, segmented as required. Returns bytes sent or IB_E*. */
/* Standalone sends share fc_timeout across all flow-control blocks.
 * Reliable bus calls also apply the remaining attempt deadline. */
int ib_can_tp_send(ib_can_tp_t *tp, const uint8_t *buf, uint16_t len);

/*
 * Reassemble one buffer. Frames belonging to other transfers are consumed
 * and dropped. Returns bytes received, 0 on timeout or a negative IB_E*.
 * Zero polls one frame. Partial packets survive polling windows.
 */
int ib_can_tp_recv(ib_can_tp_t *tp, uint8_t *buf, uint16_t cap,
                   uint32_t timeout_ms);

/* Discard partial and queued transfers. */
void ib_can_tp_reset(ib_can_tp_t *tp);

/*
 * In memory CAN channel used by the host tests and by the PC simulation
 * board. Frames sent on one endpoint are delivered to all others.
 */
ib_can_if_t *ib_can_loopback_if(void);

/* Raw CAN backends, one per platform (see platform/<platform>/ib_can_*.c). */
ib_can_if_t *ib_can_socketcan_if(void);   /* linux    */
ib_can_if_t *ib_can_rtthread_if(void);    /* rtthread */

/*
 * The backend for the platform being built. Prefer this over calling a
 * specific factory, so the caller stays portable.
 */
ib_can_if_t *ib_can_default_if(void);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_IB_CAN_H_ */
