#ifndef _PLC_IB_MSG_H_
#define _PLC_IB_MSG_H_

#include <plc/ib/ib_proto.h>
#include <plc/plc_export.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PLCIB application messages.
 *
 * These are the payload layouts of the message types defined in ib_proto.h.
 * Keeping them in one place means the CPU module and the IO / comm modules
 * agree on a wire format that is versioned together with the protocol.
 */

/* Module states reported in a heartbeat. */
#define IB_STATE_INIT     0x00
#define IB_STATE_RUN      0x01
#define IB_STATE_STOP     0x02
#define IB_STATE_FAULT    0x03

/* Image identifiers used by IB_MSG_IO_IMAGE. */
#define IB_IMG_INPUT      0x00
#define IB_IMG_OUTPUT     0x01
#define IB_IMG_MEMORY     0x02

#define IB_DIAG_TEXT_MAX  32u

/*---------------------------------------------------------------------------*/
/* IB_MSG_HEARTBEAT                                                           */
/*                                                                           */
/* The slave unicasts this payload to the master using segmented CAN.        */
/*---------------------------------------------------------------------------*/
typedef struct
{
    uint32_t uptime_ms;   /* ms since the module started                    */
    uint8_t  state;       /* IB_STATE_*                                     */
    uint8_t  fw_major;
    uint8_t  fw_minor;
} ib_msg_heartbeat_t;

#define IB_MSG_HEARTBEAT_LEN 7u

/*---------------------------------------------------------------------------*/
/* IB_MSG_IO_IMAGE                                                            */
/*                                                                           */
/* A chunk of the IO image. offset is the byte offset inside the image,      */
/* A zero-length OUTPUT polls inputs without changing peer outputs.         */
/* The legacy slave accepts zero-offset snapshots. Negotiated IO_RANGES      */
/* carries the I and Q descriptors together in a separate message type.      */
/*---------------------------------------------------------------------------*/
#define IB_IO_IMAGE_DATA_MAX 200u

#define IB_IO_IMG_F_LAST   0x01u
#define IB_IO_IMG_F_REQACK 0x02u
/* Distinct values prevent a legacy echo from advertising support. Only
 * an empty, zero-offset OUTPUT can be a capability probe. */
#define IB_IO_IMG_F_PROBE  0x40u
#define IB_IO_IMG_F_RANGES 0x80u

typedef struct
{
    uint8_t  img;         /* IB_IMG_*                                       */
    uint8_t  flags;       /* IB_IO_IMG_F_*                                  */
    uint16_t offset;      /* byte offset inside the image                   */
    uint16_t len;         /* number of bytes in data                        */
    uint8_t  data[IB_IO_IMAGE_DATA_MAX];
} ib_msg_io_image_t;

/*---------------------------------------------------------------------------*/
/* IB_MSG_DIAG                                                                */
/*---------------------------------------------------------------------------*/
typedef struct
{
    uint16_t code;        /* module specific error code                     */
    uint8_t  severity;    /* 0 = info .. 3 = critical, matches LOG_*        */
    uint8_t  len;
    char     text[IB_DIAG_TEXT_MAX];
} ib_msg_diag_t;

/*---------------------------------------------------------------------------*/
/* IB_MSG_CONFIG                                                              */
/*                                                                           */
/* get:  key only, len = 0                                                     */
/* set:  key + value                                                          */
/* resp: key + value, len = 0 when the key is unknown                        */
/*---------------------------------------------------------------------------*/
#define IB_CFG_MAX_VALUE 32u

typedef struct
{
    uint8_t  key;
    uint8_t  len;
    uint8_t  value[IB_CFG_MAX_VALUE];
} ib_msg_config_t;

/* Well known configuration keys. */
#define IB_CFG_KEY_MODULE_TYPE   0x01
#define IB_CFG_KEY_CAN_BITRATE   0x02
#define IB_CFG_KEY_CYCLE_TIME    0x03
#define IB_CFG_KEY_WATCHDOG      0x04

/*---------------------------------------------------------------------------*/
/* IB_MSG_CMD                                                                 */
/*---------------------------------------------------------------------------*/
#define IB_CMD_START   0x01
#define IB_CMD_STOP    0x02
#define IB_CMD_RESET   0x03
#define IB_CMD_BOOT    0x04

typedef struct
{
    uint8_t cmd;
    uint8_t arg;
} ib_msg_cmd_t;

/*---------------------------------------------------------------------------*/
/* IB_MSG_ACK / IB_MSG_NAK                                                    */
/*---------------------------------------------------------------------------*/
typedef struct
{
    uint8_t ack_seq;      /* sequence number being acknowledged             */
    uint8_t status;       /* 0 = ok, otherwise an error code                */
} ib_msg_ack_t;

/*---------------------------------------------------------------------------*/
/* Packing helpers                                                            */
/*---------------------------------------------------------------------------*/
int ib_msg_pack_heartbeat(const ib_msg_heartbeat_t *m, uint8_t *buf, uint16_t cap);
int ib_msg_unpack_heartbeat(const uint8_t *buf, uint16_t len, ib_msg_heartbeat_t *m);

int ib_msg_pack_io_image(const ib_msg_io_image_t *m, uint8_t *buf, uint16_t cap);
int ib_msg_unpack_io_image(const uint8_t *buf, uint16_t len, ib_msg_io_image_t *m);

int ib_msg_pack_diag(const ib_msg_diag_t *m, uint8_t *buf, uint16_t cap);
int ib_msg_unpack_diag(const uint8_t *buf, uint16_t len, ib_msg_diag_t *m);

int ib_msg_pack_config(const ib_msg_config_t *m, uint8_t *buf, uint16_t cap);
int ib_msg_unpack_config(const uint8_t *buf, uint16_t len, ib_msg_config_t *m);

int ib_msg_pack_cmd(const ib_msg_cmd_t *m, uint8_t *buf, uint16_t cap);
int ib_msg_unpack_cmd(const uint8_t *buf, uint16_t len, ib_msg_cmd_t *m);

int ib_msg_pack_ack(const ib_msg_ack_t *m, uint8_t *buf, uint16_t cap);
int ib_msg_unpack_ack(const uint8_t *buf, uint16_t len, ib_msg_ack_t *m);

/* Human readable name of a message type, for logs. */
const char *ib_msg_type_name(uint8_t type);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_IB_MSG_H_ */
