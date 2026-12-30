#include <plc/ib/ib_can.h>

#include <plc/pal/pal.h>

#include <string.h>

/*
 * In memory CAN channel.
 *
 * Delivers frames sent by one endpoint to every other endpoint attached to
 * the same channel, exactly like a real bus would. It is used by
 *   - the host unit tests (a CPU and an IO node in one process)
 *   - the PC simulation board (bsp/sim), where no CAN controller exists
 *
 * Thread safe: endpoints may be driven from different threads, which is how
 * the PC simulation runs the CPU and IO modules.
 */

#define IB_LB_MAX_EP    4
#define IB_LB_QUEUE     64

typedef struct
{
    ib_can_frame_t q[IB_LB_QUEUE];
    uint16_t       head;
    uint16_t       tail;
} ib_lb_queue_t;

typedef struct
{
    ib_lb_queue_t ep[IB_LB_MAX_EP];
    uint8_t       used;
    pal_mutex_t   lock;
} ib_lb_channel_t;

static ib_lb_channel_t ib_lb_channel;

typedef struct
{
    ib_lb_channel_t *ch;
    uint8_t          self;
} ib_lb_ctx_t;

static ib_lb_ctx_t   ib_lb_ctx[IB_LB_MAX_EP];
static ib_can_if_t   ib_lb_if[IB_LB_MAX_EP];
static bool          ib_lb_ready = false;

static bool ib_lb_push(ib_lb_queue_t *q, const ib_can_frame_t *f)
{
    uint16_t next = (uint16_t)((q->head + 1u) % IB_LB_QUEUE);

    if (next == q->tail) {
        return false;                    /* queue full, frame dropped     */
    }
    q->q[q->head] = *f;
    q->head = next;
    return true;
}

static bool ib_lb_pop(ib_lb_queue_t *q, ib_can_frame_t *f)
{
    if (q->head == q->tail) {
        return false;
    }
    *f = q->q[q->tail];
    q->tail = (uint16_t)((q->tail + 1u) % IB_LB_QUEUE);
    return true;
}

static int ib_lb_open(ib_can_if_t *can, const char *device, uint32_t bitrate)
{
    (void)can;
    (void)device;
    (void)bitrate;
    return 1;
}

static int ib_lb_send(ib_can_if_t *can, const ib_can_frame_t *frame)
{
    ib_lb_ctx_t *ctx = (ib_lb_ctx_t *)can->ctx;
    uint8_t      i;

    if (ctx == NULL) {
        return IB_EARG;
    }

    pal_mutex_lock(&ctx->ch->lock);
    for (i = 0; i < IB_LB_MAX_EP; i++) {
        if ((ctx->ch->used & (1u << i)) == 0u) {
            continue;
        }
        if (i == ctx->self) {
            continue;                    /* do not loop back to ourselves */
        }
        (void)ib_lb_push(&ctx->ch->ep[i], frame);
    }
    pal_mutex_unlock(&ctx->ch->lock);

    return IB_OK;
}

static int ib_lb_recv(ib_can_if_t *can, ib_can_frame_t *frame, uint32_t timeout_ms)
{
    ib_lb_ctx_t *ctx = (ib_lb_ctx_t *)can->ctx;
    uint64_t     start;

    if (ctx == NULL) {
        return IB_EARG;
    }

    start = pal_time_ms();

    while (true) {
        bool got;
        uint64_t now;

        pal_mutex_lock(&ctx->ch->lock);
        got = ib_lb_pop(&ctx->ch->ep[ctx->self], frame);
        pal_mutex_unlock(&ctx->ch->lock);

        if (got) {
            return 1;
        }

        now = pal_time_ms();
        if (timeout_ms != UINT32_MAX && now - start >= timeout_ms) {
            return 0;                    /* timeout                       */
        }

        /*
         * Yield rather than sleep: a sleep would add a full millisecond of
         * dead time to every frame, which is far more than the exchange
         * itself costs. The channel only exists on the host and in the PC
         * simulation, where a short spin is acceptable.
         */
        pal_yield();
    }
}

static void ib_lb_close(ib_can_if_t *can)
{
    ib_lb_ctx_t *ctx = (ib_lb_ctx_t *)can->ctx;

    if (ctx == NULL) {
        return;
    }
    pal_mutex_lock(&ctx->ch->lock);
    ctx->ch->used &= (uint8_t)~(1u << ctx->self);
    can->ctx = NULL;
    pal_mutex_unlock(&ctx->ch->lock);
}

ib_can_if_t *ib_can_loopback_if(void)
{
    uint8_t i;

    if (!ib_lb_ready) {
        memset(&ib_lb_channel, 0, sizeof(ib_lb_channel));
        if (pal_mutex_init(&ib_lb_channel.lock) != PAL_OK)
            return NULL;
        for (i = 0; i < IB_LB_MAX_EP; i++) {
            ib_lb_if[i].name  = "can-loopback";
            ib_lb_if[i].open  = ib_lb_open;
            ib_lb_if[i].send  = ib_lb_send;
            ib_lb_if[i].recv  = ib_lb_recv;
            ib_lb_if[i].close = ib_lb_close;
            ib_lb_if[i].ctx   = &ib_lb_ctx[i];

            ib_lb_ctx[i].ch   = &ib_lb_channel;
            ib_lb_ctx[i].self = i;
        }
        ib_lb_ready = true;
    }

    ib_can_if_t *endpoint = NULL;
    pal_mutex_lock(&ib_lb_channel.lock);
    for (i = 0; i < IB_LB_MAX_EP; i++) {
        if ((ib_lb_channel.used & (1u << i)) == 0u) {
            ib_lb_channel.used |= (uint8_t)(1u << i);
            ib_lb_channel.ep[i].head = ib_lb_channel.ep[i].tail = 0;
            endpoint = &ib_lb_if[i];
            endpoint->ctx = &ib_lb_ctx[i];
            break;
        }
    }
    pal_mutex_unlock(&ib_lb_channel.lock);
    return endpoint;                         /* no free endpoint              */
}
