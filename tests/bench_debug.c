/* Opt-in only: one TCP connection on loopback and the normal scan boundary. */
#include "unit/debug_fixture.h"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <stdatomic.h>

static int client, peer;
static atomic_bool quit;
static uint8_t reply[SAMPLE_MAX + 10], batch[1024];
static size_t batch_len;

static void *serve(void *unused)
{
    REQUIRE(pal_sock_set_nodelay(peer) == PAL_OK);
    dbg_session(peer);
    REQUIRE(pal_sock_close(peer) == PAL_OK);
    return NULL;
}

static void *scan(void *unused)
{
    while (!atomic_load(&quit)) {
        uint32_t delay = plc_runtime_cycle();
        if (delay >= 1000)
            pal_sleep_ms(delay / 1000);
        else if (delay)
            pal_sleep_us(delay);
    }
    return NULL;
}

static void connect_pair(bool slow)
{
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(listener >= 0);
    REQUIRE(!bind(listener, (struct sockaddr *)&addr, sizeof addr));
    socklen_t len = sizeof addr;
    REQUIRE(!getsockname(listener, (struct sockaddr *)&addr, &len));
    REQUIRE(!listen(listener, 1));
    client = socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(client >= 0);
    if (slow)
        REQUIRE(pal_sock_set_rcvbuf(client, 4096) == PAL_OK);
    REQUIRE(!connect(client, (struct sockaddr *)&addr, len));
    peer = accept(listener, NULL, NULL);
    REQUIRE(peer >= 0);
    close(listener);
    if (slow)
        REQUIRE(pal_sock_set_sndbuf(peer, 4096) == PAL_OK);
    REQUIRE(pal_sock_set_nodelay(client) == PAL_OK);
    REQUIRE(pal_sock_set_rcvtimeo_ms(client, 5000) == PAL_OK);
    REQUIRE(pal_sock_set_sndtimeo_ms(client, 5000) == PAL_OK);
}

static void transmit(const uint8_t *p, size_t n)
{
    while (n) {
        ssize_t count = send(client, p, n, 0);
        REQUIRE(count > 0);
        p += count;
        n -= count;
    }
}

static void receive(uint8_t *p, size_t n)
{
    while (n) {
        ssize_t count = recv(client, p, n, 0);
        REQUIRE(count > 0);
        p += count;
        n -= count;
    }
}

static void exchange(size_t size, bool slow)
{
    const uint8_t cmd = DBG_CMD_GET_V;
    if (!size) {
        /* Wait for ACK before transmitting the batch, then fence with IDLE. */
        transmit(batch, 1);
        receive(reply, 2);
        REQUIRE(reply[0] == DBG_CMD_SET_V && reply[1] == PLC_STATE_STARTED);
        transmit(batch + 1, batch_len - 1);
        receive(reply, 2);
        REQUIRE(reply[0] == DBG_CMD_IDLE && reply[1] == PLC_STATE_STARTED);
        return;
    }
    transmit(&cmd, 1);
    if (slow) {
        receive(reply, 2);
        plc_scan_stats_t start = plc_runtime_stats();
        pal_sleep_ms(60);
        plc_scan_stats_t end = plc_runtime_stats();
        printf("slow reader 60ms: scans=%llu skipped=%llu overruns=%llu\n",
               (unsigned long long)(end.scans - start.scans),
               (unsigned long long)(end.skipped - start.skipped),
               (unsigned long long)(end.overruns - start.overruns));
        REQUIRE(end.scans > start.scans);
        receive(reply + 2, size + 8);
    } else {
        receive(reply, size + 10);
    }
    uint32_t length, tick;
    memcpy(&length, reply + 2, 4);
    memcpy(&tick, reply + 6, 4);
    REQUIRE(reply[0] == cmd && reply[1] == PLC_STATE_STARTED);
    REQUIRE(length == size + 4 && tick == TICK && !memcmp(reply + 10, sample, size));
}

static int compare(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static void measure(size_t size, unsigned count, unsigned pace_us)
{
    uint64_t latency[3000];
    REQUIRE(count <= sizeof latency / sizeof *latency);
    plc_runtime_lock();
    sample_size = size;
    unsigned before = resumed;
    plc_runtime_unlock();
    for (int i = 0; i < 100; ++i)
        exchange(size, false);
    plc_scan_stats_t start = plc_runtime_stats();
    uint64_t begin = pal_time_us();
    for (unsigned i = 0; i < count; ++i) {
        uint64_t sent = pal_time_us();
        exchange(size, false);
        latency[i] = pal_time_us() - sent;
        if (pace_us && latency[i] < pace_us)
            pal_sleep_us((uint32_t)(pace_us - latency[i]));
    }
    uint64_t elapsed = pal_time_us() - begin;
    plc_scan_stats_t end = plc_runtime_stats();
    if (!size) {
        plc_runtime_lock();
        REQUIRE(registered == VARIABLES && resumed - before == count + 100);
        plc_runtime_unlock();
    }
    qsort(latency, count, sizeof *latency, compare);
    printf("%s %6zu pace=%u n=%u p50=%llu p99=%llu us req/s=%.0f scans=%llu skipped=%llu overruns=%llu\n",
           size ? "GET_V" : "SET_V", size ? size : (size_t)VARIABLES, pace_us, count,
           (unsigned long long)latency[count / 2 - 1],
           (unsigned long long)latency[count * 99 / 100 - 1], count * 1e6 / elapsed,
           (unsigned long long)(end.scans - start.scans),
           (unsigned long long)(end.skipped - start.skipped),
           (unsigned long long)(end.overruns - start.overruns));
}

int main(void)
{
    pal_thread_t scanner, server;
    debug_fixture_init();
    batch_len = make_set_v(batch);
    REQUIRE(!pal_thread_create(&scanner, scan, NULL, 0, 0));
    for (int slow = 0; slow <= 1; ++slow) {
        connect_pair(slow);
        REQUIRE(!pal_thread_create(&server, serve, NULL, 0, 0));
        if (slow) {
            plc_runtime_lock();
            sample_size = SAMPLE_MAX;
            plc_runtime_unlock();
            exchange(SAMPLE_MAX, true);
        } else {
            for (unsigned round = 1; round <= 3; ++round) {
                printf("round %u\n", round);
                measure(64, 300, 2000);
                measure(64, 3000, 0);
                measure(4096, 3000, 0);
                measure(SAMPLE_MAX, 1000, 0);
                measure(0, 1000, 0);
            }
        }
        REQUIRE(!shutdown(client, SHUT_WR));
        REQUIRE(recv(client, reply, 1, 0) == 0);
        close(client);
        REQUIRE(!pal_thread_join(&server));
    }
    atomic_store(&quit, true);
    REQUIRE(!pal_thread_join(&scanner));
    return 0;
}
