/* Byte-stream regression with deterministic short I/O, EOF and timeouts. */
#include "debug_fixture.h"
#include <limits.h>

static uint8_t input[2048], output[SAMPLE_MAX + 64];
static size_t length, received, sent, stop_at;
static int read_cap, write_cap;
static unsigned reads, writes, freed;
static bool delay_write, expire_write, fail_read;
static unsigned long long now;

int CreateTcpSvrSocket(char *addr, unsigned short port) { abort(); }
int pal_sock_accept(int fd, pal_sockaddr_t *peer) { abort(); }
int pal_sock_close(int fd) { abort(); }
int pal_sock_set_nodelay(int fd) { abort(); }
unsigned long long get_system_milliseconds(void) { return now; }

int TcpRecv(int fd, void *data, int n, int flags)
{
    REQUIRE(n > 0);
    if (received == length)
        return fail_read ? -1 : 0;
    if (n > read_cap) n = read_cap;
    if ((size_t)n > length - received) n = (int)(length - received);
    memcpy(data, input + received, n);
    received += n;
    ++reads;
    return n;
}

int TcpSend(int fd, void *data, int n, int flags)
{
    REQUIRE(n > 0);
    if (sent == stop_at) return -1;
    if (n > write_cap) n = write_cap;
    if ((size_t)n > stop_at - sent) n = (int)(stop_at - sent);
    REQUIRE(sent + n <= sizeof output);
    if (sent == 2 && delay_write) {
        /* A stalled transport must not own the scan boundary. */
        plc_scan_stats_t start = plc_runtime_stats();
        pal_sleep_ms(8);
        plc_runtime_cycle();
        REQUIRE(plc_runtime_stats().scans > start.scans);
    }
    if (sent == 2 && expire_write)
        now += PLC_DBG_TIMER_THR + 1;
    memcpy(output + sent, data, n);
    sent += n;
    ++writes;
    return n;
}

static void reset_io(void)
{
    received = sent = reads = writes = 0;
    read_cap = write_cap = INT_MAX;
    stop_at = sizeof output;
    delay_write = expire_write = fail_read = false;
}

static uint32_t word(unsigned offset)
{
    uint32_t value;
    memcpy(&value, output + offset, 4);
    return value;
}

static void poison(void)
{
    ++freed;
    memset(sample, 0xcd, sample_size);
}

static void monitor(unsigned size, int cap)
{
    reset_io();
    write_cap = cap;
    delay_write = size == SAMPLE_MAX;
    sample_size = size;
    static uint8_t expected[SAMPLE_MAX];
    memcpy(expected, sample, size);
    app.dbg_data_free = poison;
    unsigned before = freed;
    input[0] = DBG_CMD_GET_V;
    input[1] = DBG_CMD_IDLE;
    length = 2;
    dbg_session(1);
    REQUIRE(sent == size + 12 && freed == before + 1);
    REQUIRE(output[0] == DBG_CMD_GET_V && output[1] == PLC_STATE_STARTED);
    REQUIRE(word(2) == size + 4 && word(6) == TICK);
    REQUIRE(!memcmp(output + 10, expected, size));
    REQUIRE(output[sent - 2] == DBG_CMD_IDLE && output[sent - 1] == PLC_STATE_STARTED);
    memcpy(sample, expected, size);
    if (cap == INT_MAX) {
        printf("GET_V %u bytes: %u sends including ACK\n", size, writes - 1);
        REQUIRE(writes - 1 == 1 + (size + 8 + USHRT_MAX - 1) / USHRT_MAX);
    }
}

static void batch(int cap)
{
    reset_io();
    read_cap = write_cap = cap;
    unsigned before = resumed;
    length = make_set_v(input);
    dbg_session(1);
    REQUIRE(sent == 4 && output[0] == DBG_CMD_SET_V && output[2] == DBG_CMD_IDLE);
    REQUIRE(output[1] == PLC_STATE_STARTED && output[3] == PLC_STATE_STARTED);
    REQUIRE(registered == VARIABLES && resumed == before + 1);
    if (cap == INT_MAX) {
        printf("SET_V %d variables: %u receives including command\n", VARIABLES, reads - 1);
        REQUIRE(reads - 1 == 3);
    }
}

static void split_force(void)
{
    /* A maximum-length force straddles the 1 KiB read-ahead boundary.
     * The next command is already available but belongs to another frame. */
    reset_io();
    length = make_set_v(input);
    input[length - 6] = 255;
    memset(input + length - 1, 0x5a, 255 - 4);
    length += 255 - 4;
    input[length - 1] = DBG_CMD_IDLE;
    uint32_t body = (uint32_t)length - 6;
    memcpy(input + 1, &body, 4);
    unsigned before = resumed;
    dbg_session(1);
    REQUIRE(registered == VARIABLES && resumed == before + 1);
    REQUIRE(sent == 4 && output[2] == DBG_CMD_IDLE && reads == 5);
}

static void direct_variables(void)
{
    static const uint8_t commands[] = {
        DBG_CMD_VAR_WRITE, 7, 0, 0, 0, 4, 1, 2, 3, 4,
        DBG_CMD_VAR_READ, 7, 0, 0, 0,
        DBG_CMD_VAR_READ, 8, 0, 0, 0
    };
    static const uint8_t expected[] = {
        DBG_CMD_VAR_WRITE, PLC_STATE_STARTED,
        DBG_CMD_VAR_READ, PLC_STATE_STARTED, 5, 0, 0, 0, 4, 1, 2, 3, 4,
        DBG_CMD_VAR_READ, PLC_STATE_STARTED, 1, 0, 0, 0, 0
    };
    reset_io();
    read_cap = write_cap = 1;
    memcpy(input, commands, sizeof commands);
    length = sizeof commands;
    dbg_session(1);
    REQUIRE(sent == sizeof expected && !memcmp(output, expected, sent));
}

static void disconnects(void)
{
    reset_io();
    length = make_set_v(input) - 2; /* EOF in the last forced value */
    unsigned before = resumed;
    dbg_session(1);
    REQUIRE(sent == 2 && registered == VARIABLES - 1 && resumed == before);
    reset_io();
    fail_read = true;
    length = 12;
    dbg_session(1);
    REQUIRE(sent == 2 && registered == 1 && resumed == before);

    reset_io();
    input[0] = DBG_CMD_GET_V;
    length = 1;
    sample_size = SAMPLE_MAX + 1; /* no new data */
    dbg_session(1);
    REQUIRE(sent == 6 && word(2) == 0);
    reset_io();
    sample_size = SAMPLE_MAX;
    stop_at = 777;
    dbg_session(1);
    REQUIRE(sent == stop_at);
    reset_io();
    write_cap = 2;
    expire_write = true;
    input[1] = DBG_CMD_IDLE;
    length = 2;
    dbg_session(1);
    REQUIRE(sent == 6 && output[4] == DBG_CMD_IDLE && output[5] == PLC_STATE_STARTED);
    reset_io();
    length = 0;
    dbg_session(1);
    REQUIRE(!sent);
}

int main(void)
{
    debug_fixture_init();
    monitor(0, 1);
    monitor(64, INT_MAX);
    monitor(504, INT_MAX);
    monitor(505, INT_MAX);
    monitor(4096, INT_MAX);
    monitor(USHRT_MAX - 8, INT_MAX);
    monitor(USHRT_MAX - 7, INT_MAX);
    monitor(SAMPLE_MAX, INT_MAX);
    monitor(SAMPLE_MAX, 257);
    monitor(64, 1);
    batch(INT_MAX);
    batch(3);
    batch(1);
    split_force();
    direct_variables();
    disconnects();
    batch(7);
    return 0;
}
