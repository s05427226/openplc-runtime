#include <net.h>

#include <plc/pal/pal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <pb_decode.h>
#include "config.pb.h"
#include "plc/plc_network.h"

#include <plc_config.h>
#include <plc_backup.h>
#include <plc/plc_dbg.h>
#include <plc/plc_break.h>
#include <plc_file.h>
#include <plc/plc_hw.h>
#include <plc_rtc.h>
#include <plc_wait_tmr.h>

#define DBG_PORT     6666

extern const plc_app_abi_t plc_app_default;
extern plc_app_abi_t *PLC_APP;
static bool plc_dbg_mode = false;

extern bool plc_app_is_valid(void);
extern void plc_app_cstratup(void);

//====================================================================================
static plc_dbg_proto_t plc_dbg_ctrl = {.state = GET_CMD};

static plc_programmer_t plc_programmer = {.block = 0, .pgbuf = {0, }};

static uint64_t g_ui_check_sum = 0;
static uint64_t g_ui_block_num = 0;
static uint32_t g_ui_download_status = DONWLOAD_NONE;
static char g_md5[32] = {0, };

static uint32_t g_ui_download_file_block = 0;
static plc_tx_fileinfo_t g_download_file_info = {.filelen = 0, .filename = {0, }};

static int g_fd = -1;
static int g_client = -1;

/*---------------------------------------------------------------------------*/
/* This function is used to write data to socket. */
int dbg_srv_write(unsigned char *d, unsigned short n)
{
    /* g_client is only touched by the single dbg_server thread. Never disable
     * interrupts around a blocking socket call: on bare-metal / RT-Thread that
     * would stall the PLC scan and timer tick for up to the socket timeout. */
    if (g_client > 0)
        return TcpSend(g_client, d, n, 0);
    return 0; /*Return number of bytes written.*/
}

/* This function is used to read data from socket. */
int dbg_srv_read(unsigned char *d, unsigned short n)
{
    if (g_client > 0)
        return TcpRecv(g_client, d, n, 0);
    return 0; /*Return number of bytes red.*/
}

void dbg_init(void)
{
    /* The debug server port defaults to DBG_PORT and can be overridden with
     * the PLC_DBG_PORT environment variable: the PLCEdge IDE permanently
     * occupies 6666 with its classic Beremiz protocol, so the program
     * debugger must be able to run its runtime instance on another port. */
    int port = DBG_PORT;
    const char *env = getenv("PLC_DBG_PORT");
    if (NULL != env && atoi(env) > 0)
        port = atoi(env);

    /* CreateTcpSvrSocket returns the fd or PAL_SOCKET_INVALID (-1) on error;
     * the old truthiness check treated -1 as success and let a second runtime
     * instance spin on accept(-1) while believing it owned the port. */
    g_fd = CreateTcpSvrSocket(NULL, port);
    if(g_fd >= 0)
    {
        printf("Create dbg socket on %d successfully.\n", port);
    }
    else
    {
        printf("Create dbg socket on %d failed.\n", port);
        return;
    }

    plc_dbg_ctrl.state = GET_CMD;
    plc_dbg_ctrl.timer = 0;
    plc_dbg_ctrl.data_hook = (void (*)(void)) 0;

    {
        static pal_thread_t dbg_thread;

        if (pal_thread_create(&dbg_thread, dbg_server, NULL,
                              PAL_THREAD_STACK_DEFAULT, 0) != PAL_OK)
        {
            printf("Failed to create dbg server thread.\n");
            return;
        }
        printf("Create dbg server thread success.\n");
    }
}


/*---------------------------------------------------------------------------*/
/* Debugger extension helpers */

/* Storage of a variable by VARIABLES.csv index: address + size.
 *
 * For dynamically loaded apps the entry point is resolved by symbol name
 * instead of the ABI struct field: an app built against an older ABI has no
 * dbg_var_ptr field at all, and reading past its (shorter) ABI struct would
 * fetch garbage - calling it crashes the whole runtime (observed: a stale
 * debugger client deploying an old dll, then VAR_READ jumped to 0xffffffff).
 * The statically linked default app always matches the runtime layout, so its
 * ABI field is used directly. */
extern void *get_app_sym(const char *name);

static const void *dbg_var_ptr(uint32_t idx, uint8_t *sz)
{
    typedef const void *(*var_ptr_fn_t)(uint32_t, uint8_t *);
    plc_app_abi_t *app = plc_curr_app;
    var_ptr_fn_t fn;
    const void *ptr;
    uint8_t size = 0;

    if (NULL == app)
        return NULL;

    if (app == &plc_app_default)
        fn = app->dbg_var_ptr;
    else
        fn = (var_ptr_fn_t) get_app_sym("dbg_var_ptr");

    if (NULL == fn)
        return NULL;

    ptr = fn(idx, &size);
    if (NULL == ptr || 0 == size)
        return NULL;
    *sz = size;
    return ptr;
}

/* Apply a BP_SET / BP_CLR request. The header is in tr.bp_hdr, an optional
 * cfunc name (name_len bytes, not NUL terminated) in tr_buf.data. */
static void plc_dbg_bp_apply(bool is_set)
{
    bp_hdr_t *h = &plc_dbg_ctrl.tr.bp_hdr;

    if (DBG_BP_TYPE_CFUNC == h->type)
    {
        if (is_set)
            plc_dbg_bp_add_cfunc((char *) &plc_dbg_ctrl.tr_buf.data[0], h->name_len);
        else
            plc_dbg_bp_del_cfunc(h->name_len ? (char *) &plc_dbg_ctrl.tr_buf.data[0] : NULL,
                                 h->name_len);
    }
    else
    {
        if (is_set)
            plc_dbg_bp_add_st(h->id);
        else
            plc_dbg_bp_del_st(h->id);
    }
}

void dbg_handler(void)
{
    while (1) {
        // pal_sleep_ms(3);  /* the server blocks in recv, no polling needed */

        //Check timer, break connection on timeout
        if (PLC_DBG_TIMER_THR < PLC_TIMER(plc_dbg_ctrl.timer)) {
            plc_dbg_ctrl.state = GET_CMD;
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);
            plc_dbg_ctrl.data_hook = (void (*)(void)) 0;
        }

        //Debug FSM
        switch (plc_dbg_ctrl.state) {
        case GET_CMD:
        default:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (dbg_srv_read(&plc_dbg_ctrl.cmd, 1) > 0) {
                //Handle command stage 1 (Immediate actions)
                switch (plc_dbg_ctrl.cmd) {
                case DBG_CMD_START:
                    if(!is_in_dbg_mode())
                        plc_app_start();
                    break;

                case DBG_CMD_STOP:
                    plc_app_stop();
                    break;
                }

                // Answer to host
                plc_dbg_ctrl.state = PUT_ACK;

                plc_dbg_ctrl.tr_buf.data[0] = plc_dbg_ctrl.cmd;
                plc_dbg_ctrl.tr_buf.data[1] = plc_state;

                plc_dbg_ctrl.tmp_len = 2;
                plc_dbg_ctrl.tmp = &plc_dbg_ctrl.tr_buf.data[0];
            } else {
                return;
            }
            break;

        case PUT_ACK:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.tmp_len) {
                int write_res = dbg_srv_write(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (write_res <= 0)
                    return;
                plc_dbg_ctrl.tmp += write_res;
                plc_dbg_ctrl.tmp_len -= write_res;
            } else {
                plc_dbg_ctrl.state = PARSE_CMD;
            }
            break;

        case PARSE_CMD:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);
            //Handle command stage 2
            switch (plc_dbg_ctrl.cmd) {
            case DBG_CMD_START:
            case DBG_CMD_STOP:
                plc_dbg_ctrl.state = GET_CMD;
                break;

            case DBG_CMD_DOWNLOAD:
                plc_dbg_ctrl.state = SET_DOWNLOAD_DATA;
                plc_dbg_ctrl.tmp_len = sizeof(plc_programmer_t);
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_programmer;

                if(plc_programmer.block == 0)
                    plc_file_init();
                break;

            case DBG_CMD_DOWNLOAD_BLOCKNUM:
                plc_dbg_ctrl.state = SET_DOWNLOAD_BLOCK;
                plc_dbg_ctrl.tmp_len = sizeof(g_ui_block_num);
                plc_dbg_ctrl.tmp = (uint8_t *) &g_ui_block_num;
                break;

            case DBG_CMD_DOWNLOAD_CHECKSUM:
                plc_dbg_ctrl.state = SET_DOWNLOAD_CHECKSUM;
                plc_dbg_ctrl.tmp_len = sizeof(g_ui_check_sum);
                plc_dbg_ctrl.tmp = (uint8_t *) &g_ui_check_sum;
                break;
            case DBG_CMD_DOWNLOAD_MD5:
                plc_dbg_ctrl.state = SET_DOWNLOAD_MD5;
                plc_dbg_ctrl.tmp_len = sizeof(g_md5);
                plc_dbg_ctrl.tmp = (uint8_t *)g_md5;
                break;

            case DBG_CMD_DOWNLOAD_STATUS:
                plc_dbg_ctrl.state = PUT_LC_LEN;

                plc_file_deinit();
                PLC_APP = (plc_app_abi_t *) get_entry();
                if (PLC_APP && plc_app_is_valid()) {
                    g_ui_download_status = DOWNLOAD_COMPLETE;
                    plc_curr_app = PLC_APP;
                    plc_programmer.block = 0;
                    plc_app_cstratup();
                    if (plc_iom_check_and_sort()) {
                        set_dbg_mode(true);
                        // plc_app_start();
                    } else {
                        //while(1);
                        plc_curr_app = (plc_app_abi_t *) &plc_app_default;
                    }
                } else {
                    plc_curr_app = (plc_app_abi_t *) &plc_app_default;
                    g_ui_download_status = DOWNLOAD_ERROR;
                }

                plc_dbg_ctrl.tmp_len = 4;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.data_len;
                //Than Transfer 32 bytes of data
                plc_dbg_ctrl.data_len = sizeof(g_ui_download_status);
                plc_dbg_ctrl.data = (uint8_t *) &g_ui_download_status;
                break;

            case DBG_CMD_DOWNLOAD_FILE_NAME:
                plc_dbg_ctrl.state = SET_DOWNLOAD_FILENAME;
                plc_dbg_ctrl.tmp_len = sizeof(g_download_file_info);
                plc_dbg_ctrl.tmp = (uint8_t *)&g_download_file_info;
                break;

            case DBG_CMD_DOWNLOAD_FILE_NUM:
                plc_dbg_ctrl.state = SET_DOWNLOAD_FILE_NUM;
                plc_dbg_ctrl.tmp_len = sizeof(g_ui_download_file_block);
                plc_dbg_ctrl.tmp = (uint8_t *) &g_ui_download_file_block;
                break;

            case DBG_CMD_DOWNLOAD_FILE_DATA:
                plc_dbg_ctrl.state = SET_DOWNLOAD_FILE_DATA;
                plc_dbg_ctrl.tmp_len = sizeof(plc_programmer_t);
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_programmer;

                if(plc_programmer.block == 0)
                    plc_tx_file_init(g_download_file_info.filename);
                break;

            case DBG_CMD_DOWNLOAD_FILE_STATUS:
                plc_dbg_ctrl.state = PUT_LC_LEN;

                plc_tx_file_deinit(g_download_file_info.filelen);

                g_ui_download_status = DOWNLOAD_COMPLETE;

                plc_dbg_ctrl.tmp_len = 4;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.data_len;
                //Than Transfer 32 bytes of data
                plc_dbg_ctrl.data_len = sizeof(g_ui_download_status);
                plc_dbg_ctrl.data = (uint8_t *) &g_ui_download_status;
                break;

            case DBG_CMD_RESET:
                //Enter dbg mode if not there
                set_dbg_mode(true);
                plc_backup_invalidate();
                plc_boot_mode_enter();
                break;

            case DBG_CMD_GET_V:
                plc_dbg_ctrl.state = GET_DEBUG_DATA;
                plc_dbg_ctrl.data_hook = plc_curr_app->dbg_data_free; //Free buffer when transfer ends.
                break;

            case DBG_CMD_SET_V:
                plc_dbg_ctrl.state = GET_DATA_LEN;

                plc_curr_app->dbg_suspend(0);
                plc_curr_app->dbg_vars_reset();
                //Get 4 byte data length, little endian
                plc_dbg_ctrl.tmp_len = 4;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.data_len;
                break;

            case DBG_CMD_GET_ID:
                plc_dbg_ctrl.state = PUT_ID_LEN;
                //Transfer 4 byte data length, little endian
                plc_dbg_ctrl.tmp_len = 4;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.data_len;
                //Than Transfer 32 bytes of data
                plc_dbg_ctrl.data_len = 32;
                get_last_md5(g_md5);
                plc_dbg_ctrl.data = (uint8_t *) g_md5;
                break;

            case DBG_CMD_GET_LC:
                for (uint8_t i = 0; i < 4; i++) {
                    plc_dbg_ctrl.tr_buf.log_cnt[i] = plc_curr_app->log_cnt_get(i);
                }
                plc_dbg_ctrl.state = PUT_LC_LEN;
                //Transfer 4 byte data length, little endian
                plc_dbg_ctrl.tmp_len = 4;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.data_len;
                //Than Transfer 32 bytes of data
                plc_dbg_ctrl.data_len = 16;
                plc_dbg_ctrl.data = (uint8_t *) &plc_dbg_ctrl.tr_buf.log_cnt[0];
                break;

            case DBG_CMD_GET_LM:
                plc_dbg_ctrl.state = GET_MSG_LEVEL;
                break;

            case DBG_CMD_CLR_LM:
                plc_dbg_ctrl.state = GET_CMD;
                plc_curr_app->log_cnt_reset();
                break;

            case DBG_CMD_IDLE:
            default:
                plc_dbg_ctrl.state = GET_CMD;
                break;

            case DBG_CMD_SET_RTC:
                plc_dbg_ctrl.state = GET_RTC_DATA;
                plc_dbg_ctrl.data_len = sizeof(full_time_t);
                plc_dbg_ctrl.data = (uint8_t *) &plc_dbg_ctrl.tr.set_rtc;
                break;

            /*==================================================================
             * PLC program debugger extension
             *==================================================================*/
            case DBG_CMD_DBG_STATE:
            {
                uint32_t st = PLC_DBG_ST_NO_DEBUG;
                uint32_t hit = 0;
                plc_dbg_ctx_t *ctx = plc_dbg_ctx_get();

                if (ctx->attached)
                {
                    st = ctx->state;
                    hit = ctx->hit_id;
                }
                memcpy(&plc_dbg_ctrl.tr_buf.data[0], &st, sizeof(st));
                memcpy(&plc_dbg_ctrl.tr_buf.data[4], &hit, sizeof(hit));

                plc_dbg_ctrl.state = PUT_LC_LEN;
                plc_dbg_ctrl.tmp_len = 4;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.data_len;
                plc_dbg_ctrl.data_len = 8;
                plc_dbg_ctrl.data = (uint8_t *) &plc_dbg_ctrl.tr_buf.data[0];
                break;
            }

            case DBG_CMD_DBG_RESUME:
                plc_dbg_ctx_get()->cmd = PLC_DBG_CMD_RUN;
                plc_dbg_ctrl.state = GET_CMD;
                break;

            case DBG_CMD_DBG_STEP:
            {
                plc_dbg_ctx_t *ctx = plc_dbg_ctx_get();
                if (PLC_DBG_ST_SUSPENDED == ctx->state)
                    ctx->cmd = PLC_DBG_CMD_STEP; /* waiter picks it up */
                else
                    ctx->step_pending = 1;       /* running: break at next hook */
                plc_dbg_ctrl.state = GET_CMD;
                break;
            }

            case DBG_CMD_DBG_SUSPEND:
                plc_dbg_ctx_get()->suspend_arm = 1;
                plc_dbg_ctrl.state = GET_CMD;
                break;

            case DBG_CMD_BP_SET:
                plc_dbg_ctrl.state = GET_DBG_BP_HDR;
                plc_dbg_ctrl.tmp_len = 6;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.tr_buf.data[0];
                plc_dbg_ctrl.bp_is_set = true;
                break;

            case DBG_CMD_BP_CLR:
                plc_dbg_ctrl.state = GET_DBG_BP_HDR;
                plc_dbg_ctrl.tmp_len = 6;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.tr_buf.data[0];
                plc_dbg_ctrl.bp_is_set = false;
                break;

            case DBG_CMD_VAR_READ:
                plc_dbg_ctrl.state = GET_VAR2_IDX;
                plc_dbg_ctrl.tmp_len = 4;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.tr.set_val.var_idx;
                break;

            case DBG_CMD_VAR_WRITE:
                plc_dbg_ctrl.state = GET_VARW_HDR;
                plc_dbg_ctrl.tmp_len = 5;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.tr.varw.var_idx;
                break;
            }
            break;
        //==========================================================================================
        /* Debugger extension payload and transfer states. */
        case GET_DBG_BP_HDR:
            if (plc_dbg_ctrl.tmp_len) {
                //Must read before timeout!
                int read_res = dbg_srv_read(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (read_res <= 0)
                    return;
                plc_dbg_ctrl.tmp += read_res;
                plc_dbg_ctrl.tmp_len -= read_res;
            } else {
                PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

                bp_hdr_t *h = &plc_dbg_ctrl.tr.bp_hdr;
                uint8_t *b = &plc_dbg_ctrl.tr_buf.data[0];

                h->type     = b[0];
                memcpy(&h->id, &b[1], sizeof(h->id));
                h->name_len = b[5];

                if (DBG_BP_TYPE_CFUNC == h->type && 0 < h->name_len &&
                    h->name_len <= 128) {
                    plc_dbg_ctrl.state = GET_DBG_BP_NAME;
                    plc_dbg_ctrl.data = (uint8_t *) &plc_dbg_ctrl.tr_buf.data[0];
                    plc_dbg_ctrl.data_len = h->name_len;
                    plc_dbg_ctrl.tmp_len = 0;
                    plc_dbg_ctrl.tmp = (uint8_t *) 0;
                } else {
                    h->name_len = 0;
                    plc_dbg_bp_apply(plc_dbg_ctrl.bp_is_set);
                    plc_dbg_ctrl.state = GET_CMD;
                }
            }
            break;

        case GET_DBG_BP_NAME:
            if (plc_dbg_ctrl.data_len) {
                int read_res = dbg_srv_read(plc_dbg_ctrl.data, plc_dbg_ctrl.data_len);
                if (read_res <= 0)
                    return;
                plc_dbg_ctrl.data += read_res;
                plc_dbg_ctrl.data_len -= read_res;
            } else {
                PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

                plc_dbg_bp_apply(plc_dbg_ctrl.bp_is_set);
                plc_dbg_ctrl.state = GET_CMD;
            }
            break;

        case GET_VAR2_IDX:
            if (plc_dbg_ctrl.tmp_len) {
                int read_res = dbg_srv_read(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (read_res <= 0)
                    return;
                plc_dbg_ctrl.tmp += read_res;
                plc_dbg_ctrl.tmp_len -= read_res;
            } else {
                PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

                const void *vptr = dbg_var_ptr((uint32_t) plc_dbg_ctrl.tr.set_val.var_idx,
                                               &plc_dbg_ctrl.tr.varw.val_size);
                if (vptr) {
                    memcpy(&plc_dbg_ctrl.tr_buf.data[1], vptr,
                           plc_dbg_ctrl.tr.varw.val_size);
                } else {
                    plc_dbg_ctrl.tr.varw.val_size = 0;
                }
                plc_dbg_ctrl.tr_buf.data[0] = plc_dbg_ctrl.tr.varw.val_size;

                plc_dbg_ctrl.state = PUT_LC_LEN;
                plc_dbg_ctrl.tmp_len = 4;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.data_len;
                plc_dbg_ctrl.data_len = 1 + plc_dbg_ctrl.tr.varw.val_size;
                plc_dbg_ctrl.data = (uint8_t *) &plc_dbg_ctrl.tr_buf.data[0];
            }
            break;

        case GET_VARW_HDR:
            if (plc_dbg_ctrl.tmp_len) {
                int read_res = dbg_srv_read(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (read_res <= 0)
                    return;
                plc_dbg_ctrl.tmp += read_res;
                plc_dbg_ctrl.tmp_len -= read_res;
            } else {
                PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

                varw_hdr_t *h = &plc_dbg_ctrl.tr.varw;
                uint8_t *b = (uint8_t *) &h->var_idx; /* staging: 5 raw bytes */
                h->var_idx  = (uint32_t) b[0] | ((uint32_t) b[1] << 8) |
                              ((uint32_t) b[2] << 16) | ((uint32_t) b[3] << 24);
                h->val_size = b[4];

                if (h->val_size > 0) {
                    plc_dbg_ctrl.state = GET_VARW_DATA;
                    plc_dbg_ctrl.data = (uint8_t *) &plc_dbg_ctrl.tr_buf.data[0];
                    plc_dbg_ctrl.data_len = h->val_size;
                } else {
                    plc_dbg_ctrl.state = GET_CMD;
                }
            }
            break;

        case GET_VARW_DATA:
            if (plc_dbg_ctrl.data_len) {
                int read_res = dbg_srv_read(plc_dbg_ctrl.data, plc_dbg_ctrl.data_len);
                if (read_res <= 0)
                    return;
                plc_dbg_ctrl.data += read_res;
                plc_dbg_ctrl.data_len -= read_res;
            } else {
                PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

                varw_hdr_t *h = &plc_dbg_ctrl.tr.varw;
                uint8_t sz = h->val_size;
                void *vptr = (void *) dbg_var_ptr(h->var_idx, &sz);
                if (vptr) {
                    if (sz > h->val_size)
                        sz = h->val_size;
                    if (sz > 0)
                        memcpy(vptr, &plc_dbg_ctrl.tr_buf.data[0], sz);
                }
                plc_dbg_ctrl.state = GET_CMD;
            }
            break;
        //==========================================================================================
        case GET_RTC_DATA:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.data_len) {
                //Must read before timeout!
                int read_res = dbg_srv_read(plc_dbg_ctrl.data, plc_dbg_ctrl.data_len);
                if (read_res <= 0)
                    return;
                plc_dbg_ctrl.data += read_res;
                plc_dbg_ctrl.data_len -= read_res;
            } else {
                full_time_t ftt;
                //Set RTC
                ftt.tv.tv_sec = plc_dbg_ctrl.tr.set_time.tv.tv_sec;
                ftt.tv.tv_usec = plc_dbg_ctrl.tr.set_time.tv.tv_usec;

                ftt.tz.tz_minuteswest = plc_dbg_ctrl.tr.set_time.tz.tz_minuteswest;
                ftt.tz.tz_dsttime = plc_dbg_ctrl.tr.set_time.tz.tz_dsttime;

                plc_rtc_dt_set(&ftt.tv, &ftt.tz);

                plc_dbg_ctrl.state = GET_CMD;
            }
            break;

        case SET_DOWNLOAD_DATA:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.tmp_len) {
                //Must read before timeout!
                int read_res = dbg_srv_read(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (read_res <= 0)
                    return;

                plc_dbg_ctrl.tmp += read_res;
                plc_dbg_ctrl.tmp_len -= read_res;
            } else {
                //Flash the data here
                plc_write_file((uint32_t *) &plc_programmer.pgbuf, sizeof(plc_programmer.pgbuf));

                plc_dbg_ctrl.state = GET_CMD;
            }
            break;

        case SET_DOWNLOAD_BLOCK:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.tmp_len) {
                //Must read before timeout!
                int read_res = dbg_srv_read(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (read_res <= 0)
                    return;

                plc_dbg_ctrl.tmp += read_res;
                plc_dbg_ctrl.tmp_len -= read_res;
            } else {
                //Flash the data here
                plc_write_addition((uint32_t *) &g_ui_block_num);
                plc_dbg_ctrl.state = GET_CMD;
            }
            break;

        case SET_DOWNLOAD_CHECKSUM:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.tmp_len) {
                //Must read before timeout!
                int read_res = dbg_srv_read(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (read_res <= 0)
                    return;

                plc_dbg_ctrl.tmp += read_res;
                plc_dbg_ctrl.tmp_len -= read_res;
            } else {
                //Flash the data here
                plc_write_addition((uint32_t *) &g_ui_check_sum);
                plc_dbg_ctrl.state = GET_CMD;
            }
            break;

        case SET_DOWNLOAD_MD5:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.tmp_len) {
                //Must read before timeout!
                int read_res = dbg_srv_read(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (read_res <= 0)
                    return;

                plc_dbg_ctrl.tmp += read_res;
                plc_dbg_ctrl.tmp_len -= read_res;
            } else {
                //Flash the data here
                save_md5(g_md5);
                plc_dbg_ctrl.state = GET_CMD;
            }
            break;

        case SET_DOWNLOAD_FILENAME:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.tmp_len) {
                //Must read before timeout!
                int read_res = dbg_srv_read(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (read_res <= 0)
                    return;

                plc_dbg_ctrl.tmp += read_res;
                plc_dbg_ctrl.tmp_len -= read_res;
            } else {
                plc_dbg_ctrl.state = GET_CMD;
            }
            break;

        case SET_DOWNLOAD_FILE_NUM:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.tmp_len) {
                //Must read before timeout!
                int read_res = dbg_srv_read(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (read_res <= 0)
                    return;

                plc_dbg_ctrl.tmp += read_res;
                plc_dbg_ctrl.tmp_len -= read_res;
            } else {
                plc_dbg_ctrl.state = GET_CMD;
            }
            break;

        case SET_DOWNLOAD_FILE_DATA:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.tmp_len) {
                //Must read before timeout!
                int read_res = dbg_srv_read(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (read_res <= 0)
                    return;

                plc_dbg_ctrl.tmp += read_res;
                plc_dbg_ctrl.tmp_len -= read_res;
            } else {
                //Flash the data here
                plc_write_tx_file((char *) &plc_programmer.pgbuf, sizeof(plc_programmer.pgbuf));

                plc_dbg_ctrl.state = GET_CMD;
            }
            break;

        case GET_DEBUG_DATA:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (!plc_curr_app->dbg_data_get(&plc_dbg_ctrl.tr.get_val.tick,
                                            (long unsigned int *) &plc_dbg_ctrl.data_len,
                                            (void **) &plc_dbg_ctrl.data)) {
                //Transfer data
                plc_dbg_ctrl.data_len += 4; //Must transfer tick
            } else {
                plc_dbg_ctrl.data_len = 0; //No data available
            }
            plc_dbg_ctrl.state = PUT_DEBUG_LEN;

            plc_dbg_ctrl.tmp_len = 4;
            plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.data_len;
            break;

        case PUT_DEBUG_LEN:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.tmp_len) {
                int write_res = dbg_srv_write(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (write_res <= 0)
                    return;
                plc_dbg_ctrl.tmp += write_res;
                plc_dbg_ctrl.tmp_len -= (uint8_t) write_res;
            } else {
                if (0 < plc_dbg_ctrl.data_len) {
                    //When length transfered transfer data
                    plc_dbg_ctrl.state = PUT_DEBUG_TICK;
                    plc_dbg_ctrl.tmp_len = 4;
                    plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.tr.get_val.tick;
                } else {
                    plc_dbg_ctrl.state = GET_CMD;
                }
            }
            break;

        case PUT_DEBUG_TICK:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.tmp_len) {
                int write_res = dbg_srv_write(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (write_res <= 0)
                    return;
                plc_dbg_ctrl.tmp += write_res;
                plc_dbg_ctrl.tmp_len -= (uint8_t) write_res;
                plc_dbg_ctrl.data_len -= write_res;
            } else {
                //When length transfered transfer data
                plc_dbg_ctrl.state = PUT_DATA;
            }
            break;
        //==========================================================================================
        case GET_DATA_LEN:
            if (plc_dbg_ctrl.tmp_len) {
                //Must read before timeout!
                int read_res = dbg_srv_read(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (read_res <= 0)
                    return;
                plc_dbg_ctrl.tmp += read_res;
                plc_dbg_ctrl.tmp_len -= read_res;
            } else {
                PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

                if (0 < plc_dbg_ctrl.data_len) {
                    plc_dbg_ctrl.state = GET_VAR_IDX;
                    plc_dbg_ctrl.tmp_len = 4;
                    plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.tr.set_val.var_idx;
                } else {
                    plc_curr_app->dbg_resume();
                    plc_dbg_ctrl.state = GET_CMD;
                }
            }
            break;

        case GET_VAR_IDX:
            if (plc_dbg_ctrl.tmp_len) {
                //Must read before timeout!
                int read_res = dbg_srv_read(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (read_res <= 0)
                    return;

                plc_dbg_ctrl.tmp += read_res;
                plc_dbg_ctrl.tmp_len -= read_res;
                plc_dbg_ctrl.data_len -= read_res;
            } else {
                PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

                plc_dbg_ctrl.state = GET_FORCE_LEN;
            }
            break;

        case GET_FORCE_LEN:
            if (dbg_srv_read((unsigned char *)&plc_dbg_ctrl.tmp_len, 1) > 0) {
                PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

                plc_dbg_ctrl.data_len--;
                if (0 == plc_dbg_ctrl.tmp_len) {
                    //No force data
                    plc_curr_app->dbg_var_register(plc_dbg_ctrl.tr.set_val.var_idx, (void *) 0);

                    if (0 >= plc_dbg_ctrl.data_len) {
                        //When all data transfered get next command
                        plc_curr_app->dbg_resume();
                        plc_dbg_ctrl.state = GET_CMD;
                    } else {
                        plc_dbg_ctrl.state = GET_VAR_IDX;
                        plc_dbg_ctrl.tmp_len = 4;
                        plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.tr.set_val.var_idx;
                    }
                } else {
                    plc_dbg_ctrl.state = GET_FORCE_DATA;
                    plc_dbg_ctrl.data = (uint8_t *) &plc_dbg_ctrl.tr_buf.data[0];
                }
            } else {
                return;
            }
            break;

        case GET_FORCE_DATA:
            if (plc_dbg_ctrl.tmp_len) {
                int read_res;
                //Must read before timeout!
                read_res = dbg_srv_read(plc_dbg_ctrl.data, plc_dbg_ctrl.tmp_len);
                if (read_res <= 0)
                    return;

                plc_dbg_ctrl.data += read_res;
                plc_dbg_ctrl.tmp_len -= (uint8_t) read_res;
                plc_dbg_ctrl.data_len -= read_res;
                //Panic on error
            } else {
                PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

                plc_curr_app->dbg_var_register(plc_dbg_ctrl.tr.set_val.var_idx,
                                               &plc_dbg_ctrl.tr_buf.data[0]);
                if (0 >= plc_dbg_ctrl.data_len) {
                    //When all data transfered get next command
                    plc_curr_app->dbg_resume();
                    plc_dbg_ctrl.state = GET_CMD;
                } else {
                    plc_dbg_ctrl.state = GET_VAR_IDX;
                    plc_dbg_ctrl.tmp_len = 4;
                    plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.tr.set_val.var_idx;
                }
            }
            break;
        //==========================================================================================
        case PUT_ID_LEN:
            //==========================================================================================
        case PUT_LC_LEN:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.tmp_len) {
                int write_res = dbg_srv_write(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (write_res <= 0)
                    return;
                plc_dbg_ctrl.tmp += write_res;
                plc_dbg_ctrl.tmp_len -= (uint8_t) write_res;
            } else {
                //When length transfered transfer data
                plc_dbg_ctrl.state = PUT_DATA;
            }
            break;
        //==========================================================================================
        case GET_MSG_LEVEL:
            if (dbg_srv_read(&plc_dbg_ctrl.tr.get_log_msg.level, 1) > 0) {
                PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

                plc_dbg_ctrl.state = GET_MSG_ID;
                plc_dbg_ctrl.tmp_len = 4;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.tr.get_log_msg.msg_id;
            } else {
                return;
            }
            break;

        case GET_MSG_ID:
            if (plc_dbg_ctrl.tmp_len) {
                //Must read before timeout
                int read_res = dbg_srv_read(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (read_res <= 0)
                    return;

                plc_dbg_ctrl.tmp += read_res;
                plc_dbg_ctrl.tmp_len -= read_res;
                plc_dbg_ctrl.data_len -= read_res;
            } else {
                PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

                plc_dbg_ctrl.state = PUT_MSG_LEN;

                plc_dbg_ctrl.data_len
                    = plc_curr_app->log_msg_get(plc_dbg_ctrl.tr.get_log_msg.level,
                                                plc_dbg_ctrl.tr.get_log_msg.msg_id,
                                                &plc_dbg_ctrl.tr_buf.log_msg[0],
                                                256,
                                                (uint32_t *) &plc_dbg_ctrl.tr.get_log_msg.tick,
                                                (uint32_t *) &plc_dbg_ctrl.tr.get_log_msg.sec,
                                                (uint32_t *) &plc_dbg_ctrl.tr.get_log_msg.nsec);

                plc_dbg_ctrl.data_len += 12; // Tick+Sec+NSec+Data
                plc_dbg_ctrl.data = (uint8_t *) &plc_dbg_ctrl.tr_buf.log_msg[0];

                plc_dbg_ctrl.tmp_len = 4;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.data_len;
            }
            break;

        case PUT_MSG_LEN:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.tmp_len) {
                int write_res = dbg_srv_write(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (write_res <= 0)
                    return;
                plc_dbg_ctrl.tmp += write_res;
                plc_dbg_ctrl.tmp_len -= (uint8_t) write_res;
            } else {
                //When length transfered transfer data
                plc_dbg_ctrl.state = PUT_MSG_TICK;

                plc_dbg_ctrl.tmp_len = 4;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.tr.get_log_msg.tick;
            }
            break;

        case PUT_MSG_TICK:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.tmp_len) {
                int write_res = dbg_srv_write(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (write_res <= 0)
                    return;
                plc_dbg_ctrl.tmp += write_res;
                plc_dbg_ctrl.tmp_len -= (uint8_t) write_res;
                plc_dbg_ctrl.data_len -= write_res;
            } else {
                //When length transfered transfer data
                plc_dbg_ctrl.state = PUT_MSG_SEC;

                plc_dbg_ctrl.tmp_len = 4;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.tr.get_log_msg.sec;
            }
            break;

        case PUT_MSG_SEC:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.tmp_len) {
                int write_res = dbg_srv_write(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (write_res <= 0)
                    return;
                plc_dbg_ctrl.tmp += write_res;
                plc_dbg_ctrl.tmp_len -= (uint8_t) write_res;
                plc_dbg_ctrl.data_len -= write_res;
            } else {
                //When length transfered transfer data
                plc_dbg_ctrl.state = PUT_MSG_NSEC;

                plc_dbg_ctrl.tmp_len = 4;
                plc_dbg_ctrl.tmp = (uint8_t *) &plc_dbg_ctrl.tr.get_log_msg.nsec;
            }
            break;

        case PUT_MSG_NSEC:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (plc_dbg_ctrl.tmp_len) {
                int write_res = dbg_srv_write(plc_dbg_ctrl.tmp, plc_dbg_ctrl.tmp_len);
                if (write_res <= 0)
                    return;
                plc_dbg_ctrl.tmp += write_res;
                plc_dbg_ctrl.tmp_len -= (uint8_t) write_res;
                plc_dbg_ctrl.data_len -= write_res;
            } else {
                //When length transfered transfer data
                plc_dbg_ctrl.state = PUT_DATA;
            }
            break;
        //==========================================================================================
        case PUT_DATA:
            PLC_CLEAR_TIMER(plc_dbg_ctrl.timer);

            if (0 < plc_dbg_ctrl.data_len) {
                int write_res = dbg_srv_write(plc_dbg_ctrl.data, plc_dbg_ctrl.data_len);
                if (write_res <= 0)
                    return;
                plc_dbg_ctrl.data += write_res;
                plc_dbg_ctrl.data_len -= write_res;
            } else {
                //When all data transfered get next command
                if (plc_dbg_ctrl.data_hook) {
                    plc_dbg_ctrl.data_hook();
                    plc_dbg_ctrl.data_hook = (void (*)(void)) 0;
                }
                plc_dbg_ctrl.state = GET_CMD;
            }
            break;
        }
    }
}

void *dbg_server(void *params)
{
    (void) params;

    pal_sockaddr_t client_addr;

    pal_thread_set_name("dbg");

    while (1) {
        g_client = pal_sock_accept(g_fd, &client_addr);
        pal_sock_set_nodelay(g_client);

        dbg_handler();

        pal_sock_close(g_client);
    }

    return NULL;
}

void plc_app_start()
{
    if(plc_state == PLC_STATE_STARTED)
        return;

    /* Hand the shared debug context to the application. Apps built without
     * debug support simply ignore argv (startPLC(0, NULL) behaviour). */
    char dbg_arg[16 + 2 * sizeof(void *)];
    char *app_argv[2];
    snprintf(dbg_arg, sizeof(dbg_arg), "--dbg-ctx=0x%08lx",
             (unsigned long)(uintptr_t) plc_dbg_ctx_get());
    app_argv[0] = (char *)"plc_app";
    app_argv[1] = dbg_arg;

    plc_curr_app->start(2, app_argv);
    plc_iom_start();
    plc_state = PLC_STATE_STARTED;
}

void plc_app_stop()
{
    if(plc_state == PLC_STATE_STOPED)
        return;

    plc_state = PLC_STATE_STOPED;
    plc_iom_stop();
    plc_curr_app->stop();
}

bool is_in_dbg_mode()
{
    return plc_dbg_mode;
}

void set_dbg_mode(bool dbg)
{
    plc_dbg_mode = dbg;
}

void load_config()
{
    FILE* file = fopen("xxx.cfg", "rb");

    if (file == NULL)
    {
        perror("open xxx.cfg failed");
        return;
    }

    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    rewind(file);

    if(file_size == 0)
        return;

    uint8_t* buffer = (uint8_t*)malloc(file_size);
    if (buffer == NULL)
    {
        perror("malloc buffer failed");
        fclose(file);
        return;
    }

    fread(buffer, 1, file_size, file);
    fclose(file);

    config message;

    pb_istream_t stream = pb_istream_from_buffer(buffer, file_size);
    if (!pb_decode(&stream, config_fields, &message))
    {
        perror("pb_decode failed");
        free(buffer);
        return;
    }

    eth_desc *eth = &message.tests[0].eths[0];
    set_network("eth0", eth->ip, eth->netmask, eth->gateway);
    free(buffer);
}
