#include <plc/ib/ib_can.h>

#include <plc/pal/pal.h>

#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <net/if.h>
#include <linux/can.h>
#include <linux/can/raw.h>

/*
 * PLCIB CAN backend for Linux: SocketCAN.
 *
 * Works with any CAN controller exposed by the kernel as a network
 * interface (can0, can1, ...) and with virtual interfaces (vcan0) so the
 * whole protocol can be exercised on a development machine without
 * hardware:
 *
 *   sudo modprobe vcan
 *   sudo ip link add dev vcan0 type vcan
 *   sudo ip link set up vcan0
 *
 * Bitrate configuration is left to "ip link set can0 type can bitrate ..."
 * because that is the canonical SocketCAN way and works for every driver.
 */

typedef struct
{
    int fd;
} ib_can_sc_ctx_t;

static int ib_can_sc_open(ib_can_if_t *can, const char *device, uint32_t bitrate)
{
    ib_can_sc_ctx_t *ctx;
    struct ifreq      ifr;
    struct sockaddr_can addr;
    int               fd;

    (void)bitrate;                       /* configured with ip link       */

    if ((can == NULL) || (device == NULL)) {
        return IB_EARG;
    }

    fd = socket(PF_CAN, SOCK_RAW, CAN_RAW);
    if (fd < 0) {
        return IB_EIO;
    }

    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, device, IFNAMSIZ - 1);
    if (ioctl(fd, SIOCGIFINDEX, &ifr) < 0) {
        close(fd);
        return IB_EIO;
    }

    memset(&addr, 0, sizeof(addr));
    addr.can_family  = AF_CAN;
    addr.can_ifindex = ifr.ifr_ifindex;

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        return IB_EIO;
    }

    /* Receive timeout, so ib_can_tp_recv() can honour its timeout. */
    if (bitrate != 0u) {                 /* keep the parameter meaningful */
        struct timeval tv;
        tv.tv_sec  = 0;
        tv.tv_usec = 100000;             /* 100 ms, refined by the caller */
        (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    }

    ctx = (ib_can_sc_ctx_t *)pal_malloc(sizeof(*ctx));
    if (ctx == NULL) {
        close(fd);
        return IB_EIO;
    }
    ctx->fd = fd;
    can->ctx = ctx;

    return 1;
}

static int ib_can_sc_send(ib_can_if_t *can, const ib_can_frame_t *frame)
{
    ib_can_sc_ctx_t *ctx = (ib_can_sc_ctx_t *)can->ctx;
    struct can_frame f;

    if ((ctx == NULL) || (frame == NULL)) {
        return IB_EARG;
    }

    memset(&f, 0, sizeof(f));
    f.can_id = frame->id;
    if ((frame->flags & IB_CAN_F_EFF) != 0u) {
        f.can_id |= CAN_EFF_FLAG;
    }
    if ((frame->flags & IB_CAN_F_RTR) != 0u) {
        f.can_id |= CAN_RTR_FLAG;
    }
    f.can_dlc = frame->dlc;
    memcpy(f.data, frame->data, frame->dlc);

    if (write(ctx->fd, &f, sizeof(f)) != (ssize_t)sizeof(f)) {
        return IB_EIO;
    }
    return 1;
}

static int ib_can_sc_recv(ib_can_if_t *can, ib_can_frame_t *frame, uint32_t timeout_ms)
{
    ib_can_sc_ctx_t *ctx = (ib_can_sc_ctx_t *)can->ctx;
    struct timeval   tv;
    struct can_frame f;
    ssize_t          n;

    if ((ctx == NULL) || (frame == NULL)) {
        return IB_EARG;
    }

    tv.tv_sec  = (time_t)(timeout_ms / 1000u);
    tv.tv_usec = (suseconds_t)((timeout_ms % 1000u) * 1000u);
    (void)setsockopt(ctx->fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    n = read(ctx->fd, &f, sizeof(f));
    if (n < 0) {
        if ((errno == EAGAIN) || (errno == EWOULDBLOCK)) {
            return 0;                    /* timeout                       */
        }
        return IB_EIO;
    }
    if (n != (ssize_t)sizeof(f)) {
        return IB_EIO;
    }

    memset(frame, 0, sizeof(*frame));
    frame->id    = (f.can_id & CAN_EFF_MASK);
    frame->flags = ((f.can_id & CAN_EFF_FLAG) != 0u) ? IB_CAN_F_EFF : 0u;
    frame->dlc   = f.can_dlc;
    memcpy(frame->data, f.data, f.can_dlc);

    return 1;
}

static void ib_can_sc_close(ib_can_if_t *can)
{
    ib_can_sc_ctx_t *ctx = (ib_can_sc_ctx_t *)can->ctx;

    if (ctx == NULL) {
        return;
    }
    close(ctx->fd);
    pal_free(ctx);
    can->ctx = NULL;
}

ib_can_if_t *ib_can_socketcan_if(void)
{
    static ib_can_if_t iface = {
        "can-socketcan",
        ib_can_sc_open,
        ib_can_sc_send,
        ib_can_sc_recv,
        ib_can_sc_close,
        NULL
    };
    return &iface;
}
