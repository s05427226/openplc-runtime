#ifndef _PLC_IB_PROTO_H_
#define _PLC_IB_PROTO_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PLCIB - PLC Internal Bus protocol (link independent part).
 *
 * PLCIB connects the CPU module with the IO and communication modules of a
 * station. Today the physical layer is CAN, the design is transport neutral
 * so that a socket (TCP/UDP) or serial link can be dropped in later without
 * touching a single caller: everything above this header only ever sees
 * ib_pkt_t.
 *
 * Wire format of one packet (multi byte fields are big endian):
 *
 *   +------+-----+--------+------+-----+------+-----+------------------+--------+
 *   | 0x55 | ver |src_dst | type | seq |flags | len | payload[0..len-1]|crc16   |
 *   +------+-----+--------+------+-----+------+-----+------------------+--------+
 *      0      1      2       3      4     5      6        7..6+len        last 2
 *
 * The CRC16 covers every byte from offset 0 up to and including the last
 * payload byte, i.e. the CRC is computed over the packet as transmitted
 * before the CRC field itself.
 */

#define IB_MAGIC       0x55u   /* first byte of every packet            */
#define IB_VERSION     0x01u   /* protocol version, bumped on any change*/
#define IB_HDR_LEN     7u      /* bytes before the payload               */
#define IB_CRC_LEN     2u
#define IB_PAYLOAD_MAX 240u
#define IB_PKT_MAX     ((uint16_t)(IB_HDR_LEN + IB_PAYLOAD_MAX + IB_CRC_LEN))

/*
 * The smallest possible packet is 9 bytes (header + CRC), which already
 * exceeds the 8 byte payload of a CAN data frame. Every transfer is
 * therefore segmented by the ISO-TP layer, see ib_can.h.
 */
#define IB_PKT_MIN     ((uint16_t)(IB_HDR_LEN + IB_CRC_LEN))

/* Node addressing: 4 bit ids, 0..14 unicast, 15 broadcast. */
#define IB_NODE_MAX    0x0Fu
#define IB_NODE_BCAST  0x0Fu

/* Packet flags (ib_pkt_t.flags). */
#define IB_FLAG_ACK_REQ 0x01u  /* peer must answer with IB_MSG_ACK       */
#define IB_FLAG_RETRY   0x02u  /* sender retransmits on timeout          */

/* Message types carried in ib_pkt_t.type. */
typedef enum
{
    IB_MSG_HEARTBEAT = 0x01,   /* liveness + module state                */
    IB_MSG_IO_IMAGE  = 0x02,   /* input / output image exchange          */
    IB_MSG_DIAG      = 0x03,   /* diagnostic report                     */
    IB_MSG_CONFIG    = 0x04,   /* configuration get / set                */
    IB_MSG_ACK       = 0x05,   /* positive acknowledgement               */
    IB_MSG_NAK       = 0x06,   /* negative acknowledgement               */
    IB_MSG_CMD       = 0x07,   /* start / stop / reset command           */
    IB_MSG_IO_RANGES = 0x08,   /* negotiated, atomic I/Q range exchange  */
    IB_MSG_TYPE_CNT  = 0x09
} ib_msg_type_t;

/* One protocol data unit, transport independent. */
typedef struct ib_pkt
{
    uint8_t src;                       /* originating node id              */
    uint8_t dst;                       /* target node id or broadcast      */
    uint8_t type;                      /* ib_msg_type_t                    */
    uint8_t seq;                       /* sequence number, 0..255          */
    uint8_t flags;                     /* IB_FLAG_*                        */
    uint8_t len;                       /* payload length in bytes          */
    uint8_t payload[IB_PAYLOAD_MAX];
} ib_pkt_t;

/* Return codes. */
#define IB_OK       0
#define IB_EARG    (-1)   /* bad argument / state                       */
#define IB_EFMT    (-2)   /* malformed packet (magic/version/length)    */
#define IB_ECRC    (-3)   /* CRC mismatch                               */
#define IB_ESIZE   (-4)   /* buffer too small                           */
#define IB_ETIME   (-5)   /* no answer within the timeout               */
#define IB_ENOSUP  (-6)   /* unsupported message type or transport      */
#define IB_EIO     (-7)   /* transport error                            */

/*
 * CRC16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no xorout.
 * Chosen because it detects all single, double and odd bit errors as well
 * as burst errors up to 16 bits, which covers a corrupted CAN frame.
 */
uint16_t ib_crc16(const uint8_t *buf, uint16_t len);

/* Encode a packet into a byte buffer. Returns IB_OK or IB_ESIZE. */
int ib_pkt_encode(const ib_pkt_t *pkt, uint8_t *buf, uint16_t cap, uint16_t *out_len);

/* Decode a byte buffer into a packet. Validates magic, version, length, CRC. */
int ib_pkt_decode(const uint8_t *buf, uint16_t len, ib_pkt_t *pkt);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_IB_PROTO_H_ */
