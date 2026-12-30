#include <plc/ib/ib_can.h>

#include <plc/pal/pal.h>

#include <rtdevice.h>

#include <string.h>

/*
 * PLCIB CAN backend for RT-Thread.
 *
 * Talks to any CAN controller registered as an RT-Thread device (usually
 * named "can1" on the STM32 boards). The device is opened non blocking and
 * ib_can_tp_recv() polls with a 1 ms granularity, which is what the RT-Thread
 * CAN driver supports without a receive callback.
 */

typedef struct
{
    rt_device_t dev;
} ib_can_rt_ctx_t;

static int ib_can_rt_open(ib_can_if_t *can, const char *device, uint32_t bitrate)
{
    ib_can_rt_ctx_t *ctx;
    rt_device_t      dev;

    if ((can == NULL) || (device == NULL)) {
        return IB_EARG;
    }

    dev = rt_device_find(device);
    if (dev == NULL) {
        return IB_EIO;
    }

    if (rt_device_open(dev, RT_DEVICE_OFLAG_RDWR) != RT_EOK) {
        return IB_EIO;
    }

    /* Bitrate and filtering are configured by the board's RT-Thread settings
     * (menuconfig -> Device Drivers -> CAN), which is the RT-Thread way. */
    (void)bitrate;

    ctx = (ib_can_rt_ctx_t *)pal_malloc(sizeof(*ctx));
    if (ctx == NULL) {
        rt_device_close(dev);
        return IB_EIO;
    }
    ctx->dev = dev;
    can->ctx = ctx;

    return 1;
}

static int ib_can_rt_send(ib_can_if_t *can, const ib_can_frame_t *frame)
{
    ib_can_rt_ctx_t *ctx = (ib_can_rt_ctx_t *)can->ctx;
    struct rt_can_msg msg;

    if ((ctx == NULL) || (ctx->dev == NULL) || (frame == NULL)) {
        return IB_EARG;
    }

    memset(&msg, 0, sizeof(msg));
    msg.id  = frame->id;
    msg.ide = ((frame->flags & IB_CAN_F_EFF) != 0u) ? RT_CAN_EXTID : RT_CAN_STDID;
    if ((frame->flags & IB_CAN_F_RTR) != 0u) {
        msg.rtr = 1u;
    }
    msg.len = frame->dlc;
    memcpy(msg.data, frame->data, frame->dlc);

    if (rt_device_write(ctx->dev, 0, &msg, sizeof(msg)) != sizeof(msg)) {
        return IB_EIO;
    }
    return 1;
}

static int ib_can_rt_recv(ib_can_if_t *can, ib_can_frame_t *frame, uint32_t timeout_ms)
{
    ib_can_rt_ctx_t *ctx = (ib_can_rt_ctx_t *)can->ctx;
    struct rt_can_msg msg;
    rt_size_t        n;
    uint64_t         start = pal_time_ms();

    if ((ctx == NULL) || (ctx->dev == NULL) || (frame == NULL)) {
        return IB_EARG;
    }

    for (;;) {
        n = rt_device_read(ctx->dev, 0, &msg, sizeof(msg));
        if (n == sizeof(msg)) {
            memset(frame, 0, sizeof(*frame));
            frame->id    = msg.id;
            frame->flags = (msg.ide == RT_CAN_EXTID) ? IB_CAN_F_EFF : 0u;
            if (msg.rtr != 0u) {
                frame->flags |= IB_CAN_F_RTR;
            }
            frame->dlc = msg.len;
            memcpy(frame->data, msg.data, msg.len);
            return 1;
        }

        if (timeout_ms != UINT32_MAX && pal_time_ms() - start >= timeout_ms) {
            break;
        }
        rt_thread_mdelay(1);
    }

    return 0;                            /* timeout                       */
}

static void ib_can_rt_close(ib_can_if_t *can)
{
    ib_can_rt_ctx_t *ctx = (ib_can_rt_ctx_t *)can->ctx;

    if (ctx == NULL) {
        return;
    }
    if (ctx->dev != NULL) {
        rt_device_close(ctx->dev);
    }
    pal_free(ctx);
    can->ctx = NULL;
}

ib_can_if_t *ib_can_rtthread_if(void)
{
    static ib_can_if_t iface = {
        "can-rtthread",
        ib_can_rt_open,
        ib_can_rt_send,
        ib_can_rt_recv,
        ib_can_rt_close,
        NULL
    };
    return &iface;
}
