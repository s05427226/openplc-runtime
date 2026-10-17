#include <plc/ib/ib_msg.h>

#include <string.h>

/*
 * Application message payloads. All multi byte fields are big endian so the
 * wire format does not depend on the target endianness.
 */

#define IB_PUT8(b, v)   do { (b)[0] = (uint8_t)(v); } while (0)
#define IB_PUT16(b, v)  do { (b)[0] = (uint8_t)((uint16_t)(v) >> 8);       \
                             (b)[1] = (uint8_t)((uint16_t)(v) & 0xFFu); } while (0)
#define IB_PUT32(b, v)  do { (b)[0] = (uint8_t)((uint32_t)(v) >> 24);      \
                             (b)[1] = (uint8_t)((uint32_t)(v) >> 16);      \
                             (b)[2] = (uint8_t)((uint32_t)(v) >> 8);       \
                             (b)[3] = (uint8_t)((uint32_t)(v) & 0xFFu); } while (0)

#define IB_GET8(b)      ((uint8_t)(b)[0])
#define IB_GET16(b)     ((uint16_t)(((uint16_t)(b)[0] << 8) | (b)[1]))
#define IB_GET32(b)     ((uint32_t)(((uint32_t)(b)[0] << 24)               \
                                  | ((uint32_t)(b)[1] << 16)               \
                                  | ((uint32_t)(b)[2] << 8)                \
                                  |  (uint32_t)(b)[3]))

const char *ib_msg_type_name(uint8_t type)
{
    switch (type) {
    case IB_MSG_HEARTBEAT: return "heartbeat";
    case IB_MSG_IO_IMAGE:  return "io-image";
    case IB_MSG_DIAG:      return "diag";
    case IB_MSG_CONFIG:    return "config";
    case IB_MSG_ACK:       return "ack";
    case IB_MSG_NAK:       return "nak";
    case IB_MSG_CMD:       return "cmd";
    default:               return "unknown";
    }
}

/*---------------------------------------------------------------------------*/
/* Heartbeat                                                                  */
/*---------------------------------------------------------------------------*/

int ib_msg_pack_heartbeat(const ib_msg_heartbeat_t *m, uint8_t *buf, uint16_t cap)
{
    if ((m == NULL) || (buf == NULL)) {
        return IB_EARG;
    }
    if (cap < IB_MSG_HEARTBEAT_LEN) {
        return IB_ESIZE;
    }

    IB_PUT32(&buf[0], m->uptime_ms);
    buf[4] = m->state;
    buf[5] = m->fw_major;
    buf[6] = m->fw_minor;
    buf[7] = m->fw_patch;
    return (int)IB_MSG_HEARTBEAT_LEN;
}

int ib_msg_unpack_heartbeat(const uint8_t *buf, uint16_t len, ib_msg_heartbeat_t *m)
{
    if ((buf == NULL) || (m == NULL)) {
        return IB_EARG;
    }
    if (len < IB_MSG_HEARTBEAT_LEN) {
        return IB_EFMT;
    }

    m->uptime_ms = IB_GET32(&buf[0]);
    m->state     = buf[4];
    m->fw_major  = buf[5];
    m->fw_minor  = buf[6];
    m->fw_patch  = buf[7];
    return IB_OK;
}

/*---------------------------------------------------------------------------*/
/* IO image                                                                   */
/*---------------------------------------------------------------------------*/

int ib_msg_pack_io_image(const ib_msg_io_image_t *m, uint8_t *buf, uint16_t cap)
{
    if ((m == NULL) || (buf == NULL)) {
        return IB_EARG;
    }
    if (m->len > IB_IO_IMAGE_DATA_MAX) {
        return IB_ESIZE;
    }
    if (cap < (uint16_t)(6u + m->len)) {
        return IB_ESIZE;
    }

    buf[0] = m->img;
    buf[1] = m->flags;
    IB_PUT16(&buf[2], m->offset);
    IB_PUT16(&buf[4], m->len);
    if (m->len > 0u) {
        memcpy(&buf[6], m->data, m->len);
    }
    return (int)(6u + m->len);
}

int ib_msg_unpack_io_image(const uint8_t *buf, uint16_t len, ib_msg_io_image_t *m)
{
    if ((buf == NULL) || (m == NULL)) {
        return IB_EARG;
    }
    if (len < 6u) {
        return IB_EFMT;
    }

    m->img    = buf[0];
    m->flags  = buf[1];
    m->offset = IB_GET16(&buf[2]);
    m->len    = IB_GET16(&buf[4]);

    if (m->len > IB_IO_IMAGE_DATA_MAX) {
        return IB_EFMT;
    }
    if (len != (uint16_t)(6u + m->len)) {
        return IB_EFMT;
    }
    if (m->len > 0u) {
        memcpy(m->data, &buf[6], m->len);
    }
    return IB_OK;
}

/*---------------------------------------------------------------------------*/
/* Diagnostics                                                                */
/*---------------------------------------------------------------------------*/

int ib_msg_pack_diag(const ib_msg_diag_t *m, uint8_t *buf, uint16_t cap)
{
    if ((m == NULL) || (buf == NULL)) {
        return IB_EARG;
    }
    if (m->len > IB_DIAG_TEXT_MAX) {
        return IB_ESIZE;
    }
    if (cap < (uint16_t)(4u + m->len)) {
        return IB_ESIZE;
    }

    IB_PUT16(&buf[0], m->code);
    buf[2] = m->severity;
    buf[3] = m->len;
    if (m->len > 0u) {
        memcpy(&buf[4], m->text, m->len);
    }
    return (int)(4u + m->len);
}

int ib_msg_unpack_diag(const uint8_t *buf, uint16_t len, ib_msg_diag_t *m)
{
    if ((buf == NULL) || (m == NULL)) {
        return IB_EARG;
    }
    if (len < 4u) {
        return IB_EFMT;
    }

    m->code     = IB_GET16(&buf[0]);
    m->severity = buf[2];
    m->len      = buf[3];

    if (m->len > IB_DIAG_TEXT_MAX) {
        return IB_EFMT;
    }
    if (len != (uint16_t)(4u + m->len)) {
        return IB_EFMT;
    }
    if (m->len > 0u) {
        memcpy(m->text, &buf[4], m->len);
    }
    return IB_OK;
}

/*---------------------------------------------------------------------------*/
/* Configuration                                                              */
/*---------------------------------------------------------------------------*/

int ib_msg_pack_config(const ib_msg_config_t *m, uint8_t *buf, uint16_t cap)
{
    if ((m == NULL) || (buf == NULL)) {
        return IB_EARG;
    }
    if (m->len > IB_CFG_MAX_VALUE) {
        return IB_ESIZE;
    }
    if (cap < (uint16_t)(2u + m->len)) {
        return IB_ESIZE;
    }

    buf[0] = m->key;
    buf[1] = m->len;
    if (m->len > 0u) {
        memcpy(&buf[2], m->value, m->len);
    }
    return (int)(2u + m->len);
}

int ib_msg_unpack_config(const uint8_t *buf, uint16_t len, ib_msg_config_t *m)
{
    if ((buf == NULL) || (m == NULL)) {
        return IB_EARG;
    }
    if (len < 2u) {
        return IB_EFMT;
    }

    m->key = buf[0];
    m->len = buf[1];

    if (m->len > IB_CFG_MAX_VALUE) {
        return IB_EFMT;
    }
    if (len != (uint16_t)(2u + m->len)) {
        return IB_EFMT;
    }
    if (m->len > 0u) {
        memcpy(m->value, &buf[2], m->len);
    }
    return IB_OK;
}

/*---------------------------------------------------------------------------*/
/* Command                                                                    */
/*---------------------------------------------------------------------------*/

int ib_msg_pack_cmd(const ib_msg_cmd_t *m, uint8_t *buf, uint16_t cap)
{
    if ((m == NULL) || (buf == NULL)) {
        return IB_EARG;
    }
    if (cap < 2u) {
        return IB_ESIZE;
    }

    buf[0] = m->cmd;
    buf[1] = m->arg;
    return 2;
}

int ib_msg_unpack_cmd(const uint8_t *buf, uint16_t len, ib_msg_cmd_t *m)
{
    if ((buf == NULL) || (m == NULL)) {
        return IB_EARG;
    }
    if (len < 2u) {
        return IB_EFMT;
    }

    m->cmd = buf[0];
    m->arg = buf[1];
    return IB_OK;
}

/*---------------------------------------------------------------------------*/
/* Acknowledgement                                                            */
/*---------------------------------------------------------------------------*/

int ib_msg_pack_ack(const ib_msg_ack_t *m, uint8_t *buf, uint16_t cap)
{
    if ((m == NULL) || (buf == NULL)) {
        return IB_EARG;
    }
    if (cap < 2u) {
        return IB_ESIZE;
    }

    buf[0] = m->ack_seq;
    buf[1] = m->status;
    return 2;
}

int ib_msg_unpack_ack(const uint8_t *buf, uint16_t len, ib_msg_ack_t *m)
{
    if ((buf == NULL) || (m == NULL)) {
        return IB_EARG;
    }
    if (len < 2u) {
        return IB_EFMT;
    }

    m->ack_seq = buf[0];
    m->status  = buf[1];
    return IB_OK;
}
