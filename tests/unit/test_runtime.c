/* One debugger connection and one scan owner, with memory-only TCP and loader. */
#include <plc_config.h>
#include <plc/pal/pal.h>
#include <plc/plc_dbg.h>
#include <plc/plc_diag.h>
#include <plc/plc_network.h>
#include <plc/ib/ib_iom.h>
#include <plc/plc_break.h>
#include <plc_app_default.h>
#include <plc_file.h>
#include <plc_runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "runtime check failed at line %d: %s\n", __LINE__, #x); \
    ++failures; } } while (0)

static unsigned failures;
static plc_app_abi_t old_app, candidate;
static int fail_start, fail_rename, short_write, missing_entry;
static bool fail_close;
static unsigned old_closes, candidate_closes, starts, stops, outputs;
static uint32_t diag;
static pal_mutex_t events;
enum phase { IDLE, GET, RUN, SET, BREAKPOINT };
static enum phase pause_at, inside;
static bool issued, quit, done, premature, timed_out;
static uint8_t wire[16384], reply[128];
static size_t sent, received, length;
static const char previous[] = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
static const char id[] = "0123456789abcdef0123456789abcdef";

static bool wait_flag(bool *flag)
{
    uint64_t end = pal_time_ms() + 2000;
    do {
        pal_mutex_lock(&events);
        bool result = *flag;
        pal_mutex_unlock(&events);
        if (result) return true;
        pal_sleep_ms(1);
    } while (pal_time_ms() < end);
    return false;
}

static void barrier(enum phase where)
{
    pal_mutex_lock(&events);
    if (pause_at != where) {
        pal_mutex_unlock(&events);
        return;
    }
    inside = where;
    pause_at = IDLE;
    pal_mutex_unlock(&events);
    bool ok = true;
    if (where == BREAKPOINT) {
        plc_dbg_ctx_t *ctx = plc_dbg_ctx_get();
        ctx->state = PLC_DBG_ST_SUSPENDED;
        uint64_t end = pal_time_ms() + 2000;
        while (ctx->cmd != PLC_DBG_CMD_RUN && pal_time_ms() < end)
            ctx->yield();
        ok = ctx->cmd == PLC_DBG_CMD_RUN && !ctx->attached;
        ctx->state = PLC_DBG_ST_RUNNING;
    } else {
        ok = wait_flag(&issued);
        pal_sleep_ms(25);
    }
    pal_mutex_lock(&events);
    timed_out |= !ok;
    inside = IDLE;
    pal_mutex_unlock(&events);
}

static void arm(enum phase where)
{
    pal_mutex_lock(&events);
    issued = false;
    pause_at = where;
    pal_mutex_unlock(&events);
    uint64_t end = pal_time_ms() + 2000;
    do {
        pal_mutex_lock(&events);
        bool ready = inside == where;
        pal_mutex_unlock(&events);
        if (ready) return;
        pal_sleep_ms(1);
    } while (pal_time_ms() < end);
    CHECK(false);
}

ib_can_if_t *ib_can_default_if(void) { return ib_can_loopback_if(); }
/* Real listeners, socket operations and network configuration are forbidden
 * here. The fake connection below carries the entire debug session. */
int CreateTcpSvrSocket(char *addr, unsigned short port) { abort(); }
int pal_sock_accept(int fd, pal_sockaddr_t *peer) { abort(); }
int pal_sock_close(int fd) { abort(); }
int pal_sock_set_nodelay(int fd) { abort(); }
int set_network(const char *name, int32_t ip, int32_t mask, int32_t gw) { abort(); }
int gpio_init(void) { return 0; }
int gpio_read(int pin, int io) { barrier(GET); return 1; }
int gpio_write(int pin, int value, int io)
{
    barrier(SET);
    ++outputs;
    return 0;
}

static unsigned long long period_ns = 20000000;
static plc_scan_time_t scan_time;
static unsigned scans;

static void run(void)
{
    ++scans;
    CHECK(plc_iom.tick == scans && !plc_iom.tflg);
    if (plc_curr_app == &old_app)
        CHECK(scan_time.tick != 0);
    barrier(RUN);
    barrier(BREAKPOINT);
}
static int start(int argc, char **argv)
{
    ++starts;
    plc_dbg_ctx_get()->attached = 1;
    return fail_start;
}

static void check_boundary(void)
{
    pal_mutex_lock(&events);
    premature |= inside != IDLE;
    pal_mutex_unlock(&events);
}

static int stop(void)
{
    check_boundary();
    ++stops;
    return 0;
}

void set_plc_diag_flag(uint32_t flag, bool on)
{
    if (on) diag |= flag;
    else diag &= ~flag;
}
bool plc_dbg_jmpr_get(void) { return false; }
void plc_backup_invalidate(void) {}
void plc_boot_mode_enter(void) {}
void plc_rtc_dt_set(struct timeval *tv, struct timezone *tz) {}

static plc_app_abi_t *old_entry(void) { return &old_app; }
static plc_app_abi_t *new_entry(void) { return &candidate; }
int pal_dl_open(pal_dl_t *lib, const char *name)
{
    lib->handle = strstr(name, previous) ? &old_app : &candidate;
    return PAL_OK;
}
void *pal_dl_sym(pal_dl_t *lib, const char *symbol)
{
    if (lib->handle == &old_app) {
        if (!strcmp(symbol, "common_ticktime__")) return &period_ns;
        if (!strcmp(symbol, "plc_scan_time__")) return &scan_time;
    }
    if (missing_entry || strcmp(symbol, "__entry")) return NULL;
    return lib->handle == &old_app ? (void *)old_entry : (void *)new_entry;
}
void pal_dl_close(pal_dl_t *lib)
{
    check_boundary();
    if (lib->handle == &old_app) ++old_closes;
    if (lib->handle == &candidate) ++candidate_closes;
    lib->handle = NULL;
}
const char *pal_dl_error(void) { return "mock"; }

const char *runtime_lib_ext(void) { return ".test"; }
int runtime_rename(const char *from, const char *to)
{
    if (fail_rename && --fail_rename == 0) return PAL_FAIL;
    return pal_rename(from, to);
}
size_t runtime_fwrite(const void *ptr, size_t size, size_t n, FILE *f)
{
    if (short_write && --short_write == 0) return 0;
    return fwrite(ptr, size, n, f);
}

int runtime_fclose(FILE *f)
{
    int rc = fclose(f);
    if (!fail_close) return rc;
    fail_close = false;
    return EOF;
}

int TcpRecv(int fd, void *buf, int n, int flags)
{
    if ((size_t)n > length - received) n = (int)(length - received);
    memcpy(buf, wire + received, n);
    received += n;
    return n;
}
int TcpSend(int fd, void *buf, int n, int flags)
{
    if (sent + n > sizeof reply) return -1;
    memcpy(reply + sent, buf, n);
    sent += n;
    return n;
}

static void session(void)
{
    received = sent = 0;
    pal_mutex_lock(&events);
    issued = true;
    pal_mutex_unlock(&events);
    dbg_session(1);
    CHECK(received == length);
}

static unsigned command(uint8_t cmd)
{
    wire[0] = cmd;
    length = 1;
    session();
    CHECK(sent == 2 && reply[0] == cmd);
    return reply[1];
}

static unsigned status_reply(uint8_t cmd)
{
    wire[0] = cmd;
    length = 1;
    session();
    CHECK(sent == 10 && reply[0] == cmd && reply[2] == 4);
    return reply[6];
}

static unsigned download_image(const char *version, uint8_t first)
{
    plc_programmer_t block = {0};
    block.pgbuf[0] = first;
    length = 0;
    wire[length++] = DBG_CMD_DOWNLOAD;
    memcpy(wire + length, &block, sizeof block);
    length += sizeof block;
    wire[length++] = DBG_CMD_DOWNLOAD_MD5;
    memcpy(wire + length, version, 32);
    length += 32;
    wire[length++] = DBG_CMD_DOWNLOAD_STATUS;
    session();
    CHECK(sent == 14 && reply[4] == DBG_CMD_DOWNLOAD_STATUS && reply[6] == 4);
    return reply[10];
}

static unsigned download_as(const char *version)
{
    return download_image(version, 0);
}

static unsigned scan_count(void)
{
    plc_runtime_lock();
    unsigned count = scans;
    plc_runtime_unlock();
    return count;
}

static void check_retries(void)
{
    unsigned prior_starts = starts, prior_stops = stops, prior_scans = scan_count();
    CHECK(status_reply(DBG_CMD_DOWNLOAD_STATUS) == DOWNLOAD_COMPLETE);
    /* Polling an unfinished image must leave the stream available for its ID. */
    plc_programmer_t block = {0};
    wire[0] = DBG_CMD_DOWNLOAD;
    memcpy(wire + 1, &block, sizeof block);
    length = 1 + sizeof block;
    wire[length++] = DBG_CMD_DOWNLOAD_STATUS;
    wire[length++] = DBG_CMD_DOWNLOAD_MD5;
    memcpy(wire + length, id, 32);
    length += 32;
    wire[length++] = DBG_CMD_DOWNLOAD_STATUS;
    wire[length++] = DBG_CMD_DOWNLOAD_STATUS;
    session();
    CHECK(sent == 34 && reply[8] == DONWLOAD_NONE &&
          reply[20] == DOWNLOAD_COMPLETE && reply[30] == DOWNLOAD_COMPLETE);
    CHECK(download_as(id) == DOWNLOAD_COMPLETE);
    CHECK(download_image(id, 1) == DOWNLOAD_ERROR);
    CHECK(status_reply(DBG_CMD_DOWNLOAD_STATUS) == DOWNLOAD_ERROR);
    CHECK(download_as(id) == DOWNLOAD_COMPLETE);
    CHECK(plc_state == PLC_STATE_STARTED && plc_curr_app == &candidate);
    CHECK(starts == prior_starts && stops == prior_stops);
    for (int i = 0; i < 500 && scan_count() == prior_scans; ++i)
        pal_sleep_ms(1);
    CHECK(scan_count() > prior_scans);
}

/* Exercise the same byte stream and replies as a host sending several files
 * without reconnecting. Each command has a two-byte acknowledgement. */
static size_t expected_reply;
static void packet(uint8_t cmd, const void *data, size_t len)
{
    if (length + 1 + len > sizeof wire) abort();
    wire[length++] = cmd;
    if (len) memcpy(wire + length, data, len);
    length += len;
    expected_reply += 2;
}

static void file_header(const char *name, int32_t len, uint32_t blocks)
{
    plc_tx_fileinfo_t info = { .filelen = len };
    strcpy((char *)info.filename, name);
    packet(DBG_CMD_DOWNLOAD_FILE_NAME, &info, sizeof info);
    packet(DBG_CMD_DOWNLOAD_FILE_NUM, &blocks, sizeof blocks);
}

static void file_block(uint32_t number, uint8_t value)
{
    plc_programmer_t block = { .block = number };
    memset(block.pgbuf, value, sizeof block.pgbuf);
    packet(DBG_CMD_DOWNLOAD_FILE_DATA, &block, sizeof block);
}

static size_t file_end(void)
{
    packet(DBG_CMD_DOWNLOAD_FILE_STATUS, NULL, 0);
    expected_reply += 8;
    return expected_reply - 4;
}

static void check_bytes(const char *path, size_t len, unsigned first)
{
    FILE *f = fopen(path, "rb");
    CHECK(f != NULL);
    if (!f) return;
    for (size_t i = 0; i < len; ++i) {
        if (fgetc(f) != (int)(first + i / FRM_SIZE)) {
            CHECK(false);
            break;
        }
    }
    CHECK(fgetc(f) == EOF && !ferror(f));
    fclose(f);
}

static void check_attachments(void)
{
    unsigned prior_starts = starts, prior_stops = stops;
    length = expected_reply = 0;
    file_header("alpha.bin", 2234, 3);
    file_block(0, 1);
    file_block(1, 2);
    file_block(2, 3);
    size_t a = file_end();
    file_header("beta.bin", 50, 1);
    file_block(0, 4);
    size_t b = file_end();
    file_header("gamma.bin", 2048, 2);
    file_block(1, 5);
    file_block(2, 6);
    size_t c = file_end();
    size_t retry = file_end();
    session();
    CHECK(sent == expected_reply && reply[a] == DOWNLOAD_COMPLETE &&
          reply[b] == DOWNLOAD_COMPLETE && reply[c] == DOWNLOAD_COMPLETE &&
          reply[retry] == DOWNLOAD_COMPLETE);
    check_bytes("alpha.bin", 2234, 1);
    check_bytes("beta.bin", 50, 4);
    check_bytes("gamma.bin", 2048, 5);

    /* No partial publication on disconnect or a failed transfer. */
    length = expected_reply = 0;
    file_header("alpha.bin", 2048, 2);
    file_block(0, 9);
    session();
    check_bytes("alpha.bin", 2234, 1);
    enum { COUNT_MISMATCH, MISSING, REPEATED, EXCESS, SHORT_WRITE,
           RENAME_FAILURE, CLOSE_FAILURE, CASE_COUNT };
    for (int mode = 0; mode < CASE_COUNT; ++mode) {
        length = expected_reply = 0;
        file_header("alpha.bin", 2048, mode == COUNT_MISMATCH ? 1 : 2);
        short_write = mode == SHORT_WRITE ? 2 : 0;
        fail_rename = mode == RENAME_FAILURE ? 1 : 0;
        fail_close = mode == CLOSE_FAILURE;
        file_block(0, 8);
        if (mode != MISSING) file_block(mode == REPEATED ? 0 : 1, 9);
        if (mode == EXCESS) file_block(2, 10);
        a = file_end();
        session();
        CHECK(sent == expected_reply && reply[a] == DOWNLOAD_ERROR);
        CHECK(!short_write && !fail_rename && !fail_close);
        check_bytes("alpha.bin", 2234, 1);
    }

    length = expected_reply = 0;
    file_header("alpha.bin", 1025, 2);
    file_block(0, 7);
    file_block(2, 8);
    a = file_end();
    file_header("alpha.bin", 0, 0);
    b = file_end();
    session();
    CHECK(sent == expected_reply && reply[a] == DOWNLOAD_ERROR &&
          reply[b] == DOWNLOAD_COMPLETE);
    check_bytes("alpha.bin", 0, 0);
    CHECK(status_reply(DBG_CMD_DOWNLOAD_STATUS) == DOWNLOAD_COMPLETE);
    CHECK(plc_state == PLC_STATE_STARTED && prior_starts == starts && prior_stops == stops);
    CHECK(remove("alpha.bin") == 0);
    CHECK(remove("beta.bin") == 0);
    CHECK(remove("gamma.bin") == 0);
}

static void *scanner(void *unused)
{
    for (;;) {
        pal_mutex_lock(&events);
        bool exit = quit;
        pal_mutex_unlock(&events);
        if (exit) break;
        plc_runtime_cycle();
        pal_sleep_ms(1);
    }
    pal_mutex_lock(&events);
    done = true;
    pal_mutex_unlock(&events);
    return NULL;
}

static void rejected(void)
{
    char current[33];
    CHECK(download_as(id) == DOWNLOAD_ERROR);
    get_last_md5(current);
    CHECK(!strcmp(current, previous) && old_closes == 0);
    FILE *kept = fopen("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.test", "rb");
    CHECK(kept && fgetc(kept) == 'A');
    if (kept) fclose(kept);
    CHECK(plc_curr_app == &old_app && PLC_APP == &old_app);
    CHECK(plc_iom.l_tab == old_app.l_tab && plc_iom.m_end == 1);
    CHECK(plc_state == PLC_STATE_STOPED);
    fail_start = fail_rename = short_write = missing_entry = 0;
    CHECK(command(DBG_CMD_START) == PLC_STATE_STARTED);
    CHECK(command(DBG_CMD_STOP) == PLC_STATE_STOPED);
}

int main(void)
{
    static const uint32_t addr = 0;
    static IEC_BOOL input, output;
    static plc_loc_dsc_t i = { &input, PLC_LT_I, PLC_LSZ_X, 1, &addr, 0 };
    static plc_loc_dsc_t q = { &output, PLC_LT_Q, PLC_LSZ_X, 1, &addr, 0 };
    static plc_loc_tbl_t table[] = { &i, &q }, bad[] = { &q };
    static uint32_t weights[2], other_weight;
    pal_thread_t owner;
    char filename[40], current[33];
    const char *paths[] = { "lasttransferedPLC.md5", "lasttransferedPLC.md5.tmp",
        "tmp.bin", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.test",
        "0123456789abcdef0123456789abcdef.test", "alpha.bin", "beta.bin", "gamma.bin" };
    for (unsigned j = 0; j < sizeof paths / sizeof paths[0]; ++j) {
        FILE *exists = fopen(paths[j], "rb");
        if (exists) { fclose(exists); return 2; }
    }
    FILE *version = fopen(paths[0], "wb");
    if (!version || fputs(previous, version) < 0 || fclose(version)) return 2;
    version = fopen(paths[3], "wb");
    if (!version || fputc('A', version) < 0 || fclose(version)) return 2;
    if (pal_mutex_init(&events) || !plc_runtime_init()) return 2;
    plc_iom_init();
    old_app = plc_app_default;
    old_app.run = run;
    old_app.start = start;
    old_app.stop = stop;
    old_app.l_tab = table;
    old_app.w_tab = weights;
    old_app.l_sz = 2;
    candidate = old_app;
    candidate.l_tab = bad;
    candidate.w_tab = &other_weight;
    candidate.l_sz = 1;
    old_app.start = NULL;
    CHECK(!plc_app_boot());
    CHECK(plc_curr_app == &plc_app_default && plc_state == PLC_STATE_STOPED);
    old_app.start = start;
    old_closes = 0;
    CHECK(plc_app_boot());
    fail_start = 1;
    plc_runtime_cycle();
    CHECK(plc_state == PLC_STATE_STOPED);
    if (pal_thread_create(&owner, scanner, NULL, 0, 0)) return 2;
    CHECK(status_reply(DBG_CMD_DOWNLOAD_STATUS) == DONWLOAD_NONE);
    CHECK(command(DBG_CMD_START) == PLC_STATE_STOPED);
    CHECK(diag & PLC_DIAG_ERR_APP_CRIT);
    fail_start = 0;
    for (int p = GET; p <= BREAKPOINT; ++p) {
        CHECK(command(DBG_CMD_START) == PLC_STATE_STARTED);
        CHECK(plc_runtime_stats().period_us == 20000);
        arm(p);
        CHECK(command(DBG_CMD_STOP) == PLC_STATE_STOPED);
        unsigned before = outputs;
        pal_sleep_ms(10);
        CHECK(before == outputs && !premature && !timed_out);
    }
    /* Drop a connection after a whole data block but before its ID. */
    memset(wire, 0, sizeof wire);
    wire[0] = DBG_CMD_DOWNLOAD;
    length = 1 + sizeof(plc_programmer_t);
    session();
    CHECK(!fopen("tmp.bin", "rb"));
    for (int p = GET; p <= SET; ++p) {
        CHECK(command(DBG_CMD_START) == PLC_STATE_STARTED);
        arm(p);
        missing_entry = 1;
        rejected();
        CHECK(!premature && !timed_out);
    }
    short_write = 1;
    rejected();
    fail_rename = 1;
    rejected();
    missing_entry = 1;
    rejected();
    candidate.run = NULL;
    rejected();
    candidate.run = run;
    candidate.log_msg_post = NULL;
    rejected();
    candidate.log_msg_post = old_app.log_msg_post;
    plc_loc_dsc_t invalid = q;
    invalid.proto = 99;
    bad[0] = &invalid;
    rejected();
    bad[0] = &q;
    fail_start = 1;
    rejected();
    short_write = 2;
    rejected();
    fail_rename = 2;
    rejected();
    /* A running replacement cannot commit if its remote peer is absent. */
    CHECK(command(DBG_CMD_START) == PLC_STATE_STARTED);
    invalid.proto = IB_IOM_PROTO;
    bad[0] = &invalid;
    rejected();
    CHECK(diag & PLC_DIAG_ERR_HW_OTHER);
    bad[0] = &q;
    CHECK(candidate_closes == 11);
    CHECK(command(DBG_CMD_START) == PLC_STATE_STARTED);
    arm(BREAKPOINT);
    CHECK(download_as(id) == DOWNLOAD_COMPLETE);
    check_retries();
    check_attachments();
    CHECK(command(DBG_CMD_STOP) == PLC_STATE_STOPED);
    CHECK(old_closes == 1 && !premature && !timed_out);
    CHECK(plc_runtime_stats().period_us == PLC_CONTROL_US);
    CHECK(plc_curr_app == &candidate && PLC_APP == &candidate);
    get_last_md5(current);
    CHECK(!strcmp(current, id));
    get_so_file(filename);
    CHECK(download_as(id) == DOWNLOAD_COMPLETE); /* Identical replay, no replacement. */
    CHECK(plc_state == PLC_STATE_STOPED);
    get_last_md5(current);
    CHECK(!strcmp(current, id) && candidate_closes == 11);
    CHECK(plc_curr_app == &candidate && PLC_APP == &candidate);
    CHECK(command(DBG_CMD_START) == PLC_STATE_STARTED);
    CHECK(command(DBG_CMD_STOP) == PLC_STATE_STOPED);
    /* A successful stopped download validates start without publishing Q. */
    unsigned before_outputs = outputs;
    unsigned before_starts = starts, before_stops = stops;
    CHECK(download_as(previous) == DOWNLOAD_COMPLETE);
    CHECK(plc_state == PLC_STATE_STOPED && plc_curr_app == &old_app);
    CHECK(plc_iom.m_end == 1 && outputs == before_outputs);
    CHECK(starts == before_starts + 1 && stops == before_stops + 1);
    CHECK(candidate_closes == 12);
    get_last_md5(current);
    CHECK(!strcmp(current, previous));
    pal_mutex_lock(&events);
    quit = true;
    pal_mutex_unlock(&events);
    CHECK(wait_flag(&done));
    CHECK(pal_thread_join(&owner) == PAL_OK);
    CHECK(ib_iom_shutdown());
    remove(paths[3]);
    remove(filename);
    remove("lasttransferedPLC.md5");
    return failures ? 1 : 0;
}
