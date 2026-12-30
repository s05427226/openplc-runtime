#include <plc/ib/ib_slave.h>

#include <plc/pal/pal.h>

#if !defined(PLC_PLATFORM_rtthread) && !defined(PLC_PLATFORM_baremetal)
#include <signal.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * IO module firmware template.
 * ============================
 *
 * A complete, minimal firmware for an IO module on the internal bus. Copy
 * this file, replace the two hardware stubs at the bottom (hw_read_inputs /
 * hw_write_outputs) with the real driver for your board, and you have a
 * working module.
 *
 *   ./slave_io --node 2 --device can0 --bitrate 250000
 *
 * What it does
 *   - joins the bus as a slave and never initiates traffic
 *   - answers the CPU's IO image requests with its input image
 *   - applies the output image the CPU writes
 *   - answers start / stop / reset commands
 *   - reports a heartbeat once a second
 *
 * The bus task lives in modules/ib (ib_slave.c); this file only owns the
 * module's own hardware and its command semantics.
 */

#define APP_DEFAULT_NODE    2
#define APP_DEFAULT_BITRATE IB_IOM_CAN_BITRATE

#if !defined(PLC_PLATFORM_rtthread) && !defined(PLC_PLATFORM_baremetal)
static volatile sig_atomic_t app_run = 1;

static void request_stop(int sig)
{
    (void)sig;
    app_run = 0;
}
#else
static volatile bool app_run = true;
#endif

/*---------------------------------------------------------------------------*/
/* The module's own hardware - replace these two                              */
/*---------------------------------------------------------------------------*/

/*
 * Read the physical inputs into buf[0..len). Called once per scan.
 * The template drives a counter so the module is testable without hardware.
 */
static void hw_read_inputs(uint8_t *buf, uint16_t len)
{
    static uint32_t tick = 0;

    if (len >= 4) {
        buf[0] = (uint8_t)(tick >> 24);
        buf[1] = (uint8_t)(tick >> 16);
        buf[2] = (uint8_t)(tick >> 8);
        buf[3] = (uint8_t)(tick & 0xFFu);
    }
    tick++;
}

/*
 * Apply buf[0..len) to the physical outputs. Called once per scan.
 * The template logs only when the image actually changed, so the console
 * stays readable on a real bus where the CPU writes every cycle.
 */
static uint8_t hw_last_out[IB_SLAVE_OUTPUT_SZ];
static bool     hw_have_last = false;

static void hw_write_outputs(const uint8_t *buf, uint16_t len)
{
    if (hw_have_last && (memcmp(hw_last_out, buf, len) == 0)) {
        return;
    }
    memcpy(hw_last_out, buf, len);
    hw_have_last = true;

    printf("[io] outputs:");
    for (uint16_t i = 0; i < len && i < 8; i++) {
        printf(" %02X", buf[i]);
    }
    if (len > 8) {
        printf(" ... (%u bytes)", (unsigned)len);
    }
    printf("\n");
}

/*---------------------------------------------------------------------------*/
/* Command handling                                                           */
/*---------------------------------------------------------------------------*/

static void app_on_cmd(uint8_t cmd, uint8_t arg, void *ctx)
{
    (void)arg;
    (void)ctx;

    switch (cmd) {
    case IB_CMD_START:
        printf("[io] command: start\n");
        break;
    case IB_CMD_STOP:
        printf("[io] command: stop\n");
        break;
    case IB_CMD_RESET:
        printf("[io] command: reset\n");
        break;
    case IB_CMD_BOOT:
        printf("[io] command: enter bootloader\n");
        break;
    default:
        printf("[io] command: unknown %u\n", (unsigned)cmd);
        break;
    }
}

/*---------------------------------------------------------------------------*/
/* Main loop                                                                  */
/*---------------------------------------------------------------------------*/

static void usage(const char *prog)
{
    printf("usage: %s [--node N] [--device DEV] [--bitrate RATE]\n", prog);
    printf("  --node     this module's node id (default %d)\n", APP_DEFAULT_NODE);
    printf("  --device   CAN controller (default: platform backend)\n");
    printf("  --bitrate  CAN bitrate (default %u)\n", (unsigned)APP_DEFAULT_BITRATE);
}

int main(int argc, char **argv)
{
    uint8_t          node = APP_DEFAULT_NODE;
    const char *device = IB_IOM_CAN_DEVICE;
    uint32_t bitrate = APP_DEFAULT_BITRATE;
    uint8_t          in[IB_SLAVE_INPUT_SZ];
    uint8_t          out[IB_SLAVE_OUTPUT_SZ];
    int              i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--node") == 0 && (i + 1) < argc) {
            node = (uint8_t)atoi(argv[++i]);
        } else if (strcmp(argv[i], "--device") == 0 && (i + 1) < argc) {
            device = argv[++i];
        } else if (strcmp(argv[i], "--bitrate") == 0 && (i + 1) < argc) {
            bitrate = (uint32_t)strtoul(argv[++i], NULL, 0);
        } else {
            usage(argv[0]);
            return 1;
        }
    }

    /*
     * Unbuffered: a module's logs must appear as they happen. Line buffering
     * is not reliable when stdout is a pipe and the image is statically
     * linked, and a module that is killed loses whatever is still buffered.
     */
    setvbuf(stdout, NULL, _IONBF, 0);

    printf("[io] node %u, starting\n", (unsigned)node);

#if !defined(PLC_PLATFORM_rtthread) && !defined(PLC_PLATFORM_baremetal)
    if (signal(SIGINT, request_stop) == SIG_ERR ||
        signal(SIGTERM, request_stop) == SIG_ERR)
        return 1;
#endif

    if (ib_slave_init_device(device, bitrate, node) != IB_OK) {
        printf("[io] bus init failed on %s at %u\n", device, (unsigned)bitrate);
        return 1;
    }
    ib_slave_set_cmd_handler(app_on_cmd, NULL);
    ib_slave_set_version(1, 0);

    if (ib_slave_start() != IB_OK) {
        printf("[io] bus task did not start\n");
        return 1;
    }

    printf("[io] ready, waiting for the CPU module\n");

    /*
     * The module's own scan: read the hardware, publish the input image,
     * apply whatever the CPU has written. The bus task runs in parallel and
     * never touches the hardware.
     */
    while (app_run) {
        hw_read_inputs(in, sizeof(in));
        ib_slave_set_input(in, sizeof(in));

        ib_slave_get_output(out, sizeof(out));
        hw_write_outputs(out, sizeof(out));

        pal_sleep_ms(10);
    }

    if (ib_slave_shutdown() != IB_OK) {
        printf("[io] bus shutdown failed\n");
        return 1;
    }
    printf("[io] stopped\n");
    return 0;
}
