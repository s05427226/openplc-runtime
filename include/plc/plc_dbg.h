#ifndef _PLC_DBG_H_
#define _PLC_DBG_H_

#include <sys/time.h>

#include <iec_types_all.h>
#include <plc/plc_abi.h>
#include <plc/plc_iom.h>

//Debug serial port access functions
extern int dbg_srv_write(unsigned char *d, unsigned short n);
extern int dbg_srv_read(unsigned char *d, unsigned short n);
extern void dbg_srv_init(void);

//Debug protocol handler
//States
#define GET_CMD                             0
#define GET_DATA_LEN                        1
#define GET_VAR_IDX                         2
#define GET_FORCE_LEN                       3
#define GET_FORCE_DATA                      4

#define GET_MSG_LEN                         5
#define GET_MSG_LEVEL                       6
#define GET_MSG_ID                          7
#define PUT_MSG_LEN                         8
#define PUT_MSG_TICK                        9
#define PUT_MSG_SEC                         10
#define PUT_MSG_NSEC                        11

#define GET_DEBUG_DATA                      13
#define PUT_DEBUG_LEN                       14
#define PUT_DEBUG_TICK                      15
#define PUT_ID_LEN                          16
#define PUT_LC_LEN                          17
#define PUT_DATA                            18
#define PUT_ACK                             19
#define PARSE_CMD                           20

#define GET_RTC_DATA                        21

#define SET_DOWNLOAD_DATA                   22
#define SET_DOWNLOAD_CHECKSUM               23
#define SET_DOWNLOAD_BLOCK                  24
#define SET_DOWNLOAD_MD5                    25

#define SET_DOWNLOAD_FILENAME               26
#define SET_DOWNLOAD_FILE_NUM               27
#define SET_DOWNLOAD_FILE_DATA              28

/* PLC program debugger (plc_break.c / app_debug_shim.c) protocol states */
#define GET_DBG_BP_HDR                      30 /* type + id + name_len       */
#define GET_DBG_BP_NAME                     31
#define GET_VAR2_IDX                        32
#define GET_VARW_HDR                        33 /* idx + size                 */
#define GET_VARW_DATA                       34

//Commands
#define DBG_CMD_START                       0x61
#define DBG_CMD_STOP                        0x62
#define DBG_CMD_RESET                       0x63

#define DBG_CMD_SET_V                       0x64
#define DBG_CMD_GET_V                       0x65

#define DBG_CMD_GET_ID                      0x66

#define DBG_CMD_GET_LC                      0x67
#define DBG_CMD_GET_LM                      0x68
#define DBG_CMD_CLR_LM                      0x69

#define DBG_CMD_IDLE                        0x6a

#define DBG_CMD_SET_RTC                     0x6b

#define DBG_CMD_DOWNLOAD  					0x70
#define DBG_CMD_DOWNLOAD_CHECKSUM  			0x71
#define DBG_CMD_DOWNLOAD_BLOCKNUM  			0x72
#define DBG_CMD_DOWNLOAD_STATUS	   			0x73
#define DBG_CMD_DOWNLOAD_MD5                0x74

#define DBG_CMD_DOWNLOAD_FILE_STATUS        0x75
#define DBG_CMD_DOWNLOAD_FILE_NAME          0x76
#define DBG_CMD_DOWNLOAD_FILE_NUM           0x77
#define DBG_CMD_DOWNLOAD_FILE_DATA          0x78

/* PLC program debugger extension (0x80..) */
#define DBG_CMD_DBG_STATE                   0x80 /* query {state, hit_id}     */
#define DBG_CMD_DBG_RESUME                  0x81
#define DBG_CMD_DBG_STEP                    0x82
#define DBG_CMD_DBG_SUSPEND                 0x83
#define DBG_CMD_BP_SET                      0x84 /* {type,id,name_len,name}   */
#define DBG_CMD_BP_CLR                      0x85 /* same payload as BP_SET    */
#define DBG_CMD_VAR_READ                    0x86 /* {idx} -> {size,data}      */
#define DBG_CMD_VAR_WRITE                   0x87 /* {idx,size,data}           */

#define DBG_BP_TYPE_ST                      0
#define DBG_BP_TYPE_CFUNC                   1

#define DONWLOAD_NONE						0x00
#define DOWNLOAD_COMPLETE					0x55
#define DOWNLOAD_ERROR						0xaa

//Timer threshold
#define PLC_DBG_TIMER_THR 500

typedef union {
    unsigned long long align_header; //Align for biggest type
    unsigned long log_cnt[4];
    char log_msg[512];
    unsigned char data[512];
} tr_buf_t;

typedef struct
{
    unsigned char cmd;
} get_id_t;

typedef struct
{
    int var_idx;
    unsigned char *var_idx_ptr;
} set_val_t;

typedef struct
{
    unsigned long tick;
} get_val_t;

typedef struct
{
    unsigned char level;
    unsigned long msg_id;
    unsigned long tick;
    unsigned long sec;
    unsigned long nsec;
} get_lm_t;

typedef struct
{
    unsigned char year;
    unsigned char mon;
    unsigned char day;
    unsigned char hour;
    unsigned char min;
    unsigned char sec;
} set_rtc_t;

typedef struct
{
    struct timeval tv;
    struct timezone tz;
} full_time_t;

typedef struct
{
    uint8_t  type;     /* DBG_BP_TYPE_x */
    uint32_t id;       /* ST statement id (type == ST) */
    uint8_t  name_len; /* cfunc name length (type == CFUNC) */
} bp_hdr_t;

typedef struct
{
    uint32_t var_idx;
    uint8_t  val_size;
} varw_hdr_t;

typedef union {
    get_id_t get_id;
    set_val_t set_val;
    get_val_t get_val;
    get_lm_t get_log_msg;
    set_rtc_t set_rtc;
    full_time_t set_time;
    bp_hdr_t bp_hdr;
    varw_hdr_t varw;
} tr_vars_t;

typedef struct
{
    int state;
    uint32_t timer;
    unsigned char cmd;

    unsigned short tmp_len;
    unsigned char *tmp;

    int data_len;
    unsigned char *data;

    void (*data_hook)(void);

    bool bp_is_set; /* BP_SET / BP_CLR shared payload states */

    tr_vars_t tr;
    tr_buf_t tr_buf;
} plc_dbg_proto_t;

#define FRM_SIZE 1024

#pragma pack(1)
typedef struct
{
    uint32_t   block;
    uint8_t   pgbuf[FRM_SIZE];
} plc_programmer_t;

typedef struct
{
    int32_t   filelen;
    uint8_t   filename[FRM_SIZE];
} plc_tx_fileinfo_t;

#pragma pack()

#define PLC_STATE_STOPED 0x55
#define PLC_STATE_STARTED 0xAA

//extern void plc_boot_mode_enter(void);
extern uint8_t plc_state;

void set_dbg_mode(bool dbg);
bool is_in_dbg_mode();

extern void plc_app_start(void);
extern void plc_app_stop(void);

extern void dbg_init(void);
extern void dbg_handler(void);
extern void *dbg_server(void *);

extern void *get_entry();
void load_config();

#endif /* _PLC_DBG_H_ */
