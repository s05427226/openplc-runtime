#include <plc/ib/ib.h>

#include <plc/pal/pal.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Internal bus probe - the master side diagnostic tool.
 *
 * Talks to one module on the bus, asks for its input image, pushes an output
 * image and prints what came back. Useful both as an acceptance test on a
 * virtual CAN interface and as a field tool when a module misbehaves:
 *
 *   ./ib_probe --device vcan0 --node 1 --peer 2
 *
 * On a linux host with SocketCAN the whole exchange can be exercised without
 * any PLC hardware:
 *
 *   sudo modprobe vcan
 *   sudo ip link add dev vcan0 type vcan
 *   sudo ip link set up vcan0
 */

#define PROBE_DEFAULT_NODE  1
#define PROBE_DEFAULT_PEER  2

static ib_bus_t       probe_bus;
static ib_can_tp_t    probe_can;
static ib_transport_t probe_tp;

static int probe_connect(const char *device, uint32_t bitrate,
                         uint8_t node, uint8_t peer)
{
    ib_can_if_t *can = ib_can_default_if();

    if (can == NULL) {
        printf("no CAN backend for this platform\n");
        return -1;
    }
    if (can->open(can, device, bitrate) < 0) {
        printf("cannot open %s at %u bit/s\n", device, (unsigned)bitrate);
        return -1;
    }
    if (ib_can_tp_init(&probe_can, can, node, peer) != IB_OK) {
        printf("transport init failed\n");
        goto close;
    }
    if (ib_can_tp_transport(&probe_tp, &probe_can) != IB_OK) {
        printf("transport adapter failed\n");
        goto close;
    }
    if (ib_bus_init(&probe_bus, &probe_tp, node) != IB_OK) {
        printf("bus init failed\n");
        goto close;
    }
    probe_bus.retries     = 2;
    probe_bus.ack_timeout = 200;
    return 0;

close:
    can->close(can);
    return -1;
}

/* Ask the module for its input image, print the first bytes. */
static int probe_read_image(uint8_t peer)
{
    ib_pkt_t          req;
    ib_pkt_t          rsp;
    ib_msg_io_image_t tx;
    ib_msg_io_image_t rx;
    int               rc;

    memset(&tx, 0, sizeof(tx));
    tx.img    = IB_IMG_OUTPUT;          /* what we write to the module     */
    tx.offset = 0;
    tx.len    = 16;
    for (uint16_t i = 0; i < tx.len; i++) {
        tx.data[i] = (uint8_t)(0xA0u + i);
    }

    memset(&req, 0, sizeof(req));
    req.dst  = peer;
    req.type = (uint8_t)IB_MSG_IO_IMAGE;
    req.len  = (uint8_t)ib_msg_pack_io_image(&tx, req.payload, sizeof(req.payload));

    rc = ib_bus_request(&probe_bus, &req, &rsp, 500);
    if (rc != IB_OK) {
        printf("image request failed: %d\n", rc);
        return -1;
    }

    printf("response: type=%s src=%u len=%u\n",
           ib_msg_type_name(rsp.type), (unsigned)rsp.src, (unsigned)rsp.len);

    if (ib_msg_unpack_io_image(rsp.payload, rsp.len, &rx) != IB_OK) {
        printf("  (not an IO image)\n");
        return 0;
    }

    printf("  image=%u offset=%u len=%u flags=0x%02X\n  data:",
           (unsigned)rx.img, (unsigned)rx.offset, (unsigned)rx.len,
           (unsigned)rx.flags);
    for (uint16_t i = 0; i < rx.len && i < 16; i++) {
        printf(" %02X", rx.data[i]);
    }
    printf("\n");
    return 0;
}

/* Send a command and wait for the acknowledgement. */
static int probe_send_cmd(uint8_t peer, uint8_t cmd)
{
    ib_pkt_t    req;
    ib_msg_cmd_t c;
    int         rc;

    c.cmd = cmd;
    c.arg = 0;

    memset(&req, 0, sizeof(req));
    req.dst  = peer;
    req.type = (uint8_t)IB_MSG_CMD;
    req.len  = (uint8_t)ib_msg_pack_cmd(&c, req.payload, sizeof(req.payload));

    rc = ib_bus_send(&probe_bus, &req);
    printf("cmd %u -> %s\n", (unsigned)cmd, (rc == IB_OK) ? "acknowledged" : "no ack");
    return (rc == IB_OK) ? 0 : -1;
}

static void usage(const char *prog)
{
    printf("usage: %s [--device DEV] [--node N] [--peer N] [--bitrate RATE]\n",
           prog);
    printf("  --device   CAN controller, e.g. can0 or vcan0 (required)\n");
    printf("  --node     this node, the CPU module (default %d)\n",
           PROBE_DEFAULT_NODE);
    printf("  --peer     the module to talk to (default %d)\n",
           PROBE_DEFAULT_PEER);
    printf("  --bitrate  CAN bitrate (default 250000)\n");
}

int main(int argc, char **argv)
{
    const char *device = NULL;
    uint32_t    bitrate = 250000;
    uint8_t     node = PROBE_DEFAULT_NODE;
    uint8_t     peer = PROBE_DEFAULT_PEER;
    int         i;
    int         rc;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--device") == 0 && (i + 1) < argc) {
            device = argv[++i];
        } else if (strcmp(argv[i], "--node") == 0 && (i + 1) < argc) {
            node = (uint8_t)atoi(argv[++i]);
        } else if (strcmp(argv[i], "--peer") == 0 && (i + 1) < argc) {
            peer = (uint8_t)atoi(argv[++i]);
        } else if (strcmp(argv[i], "--bitrate") == 0 && (i + 1) < argc) {
            bitrate = (uint32_t)strtoul(argv[++i], NULL, 0);
        } else {
            usage(argv[0]);
            return 1;
        }
    }

    if (device == NULL) {
        usage(argv[0]);
        return 1;
    }

    printf("[probe] node %u -> peer %u on %s\n",
           (unsigned)node, (unsigned)peer, device);

    if (probe_connect(device, bitrate, node, peer) != 0) {
        return 1;
    }

    rc  = probe_send_cmd(peer, IB_CMD_START);
    rc |= probe_read_image(peer);
    rc |= probe_send_cmd(peer, IB_CMD_STOP);

    printf("[probe] tx_ok=%u rx_ok=%u tx_err=%u rx_err=%u crc_err=%u retx=%u\n",
           probe_bus.tx_ok, probe_bus.rx_ok,
           probe_bus.tx_err, probe_bus.rx_err,
           probe_bus.crc_err, probe_bus.retx);

    ib_bus_close(&probe_bus);
    probe_can.can->close(probe_can.can);

    if (rc != 0) {
        printf("[probe] FAILED\n");
        return 1;
    }
    printf("[probe] OK\n");
    return 0;
}
