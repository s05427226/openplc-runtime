#include <plc_file.h>

#include <plc/pal/pal.h>

#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <stdlib.h>

/*
 * Project / application file staging.
 *
 * The runtime receives the PLC application in blocks, stages them in
 * "tmp.bin" and renames the result to <md5><lib-ext>. The library extension
 * and the truncate operation are the only platform specific bits and are
 * provided by the PAL.
 */

/* The debug connection owns the stream. Only a closed, new candidate
 * is handed to the scan owner for installation. */
#define APP_ID_FILE "lasttransferedPLC.md5"
#define STAGED_ID   APP_ID_FILE ".tmp"
#define STAGED_BIN  "tmp.bin"

static FILE *stream;
static bool failed, staged_bin;
static char staged_id[33], staged_name[40];

static bool valid_id(const char *id)
{
    for (unsigned i = 0; i < 32; ++i)
        if (!id[i] || !strchr("0123456789abcdefABCDEF", id[i]))
            return false;
    return true;
}

void get_last_md5(char *id)
{
    FILE *f = fopen(APP_ID_FILE, "rb");
    memset(id, 0, 33);
    if (f) {
        if (fread(id, 1, 32, f) != 32 || !valid_id(id))
            memset(id, 0, 33);
        fclose(f);
    }
}

void get_so_file(char *filename)
{
    get_last_md5(filename);
    if (!filename[0])
        strcpy(filename, "userapp");
    strcat(filename, pal_lib_ext());
}

int plc_file_init(void)
{
#if defined(PLC_PLATFORM_rtthread) || defined(PLC_PLATFORM_baremetal)
    failed = true;
#endif
    if (!stream && !failed) {
        stream = fopen(STAGED_BIN, "wb");
        staged_bin = stream != NULL;
        failed = !stream;
    }
    return failed ? -1 : 0;
}

bool plc_write_file(const void *buffer, uint32_t len)
{
    if (!stream || failed || fwrite(buffer, 1, len, stream) != len)
        failed = true;
    return !failed;
}

bool plc_write_addition(const void *buffer)
{
    return plc_write_file(buffer, sizeof(uint64_t));
}

void plc_file_set_id(const char id[32])
{
    if (!valid_id(id))
        failed = true;
    else
        memcpy(staged_id, id, 32);
}

static bool same_image(const char *filename)
{
    FILE *incoming = fopen(STAGED_BIN, "rb");
    FILE *active = fopen(filename, "rb");
    bool equal = false;
    if (incoming && active) {
        unsigned char a[512], b[512];
        for (;;) {
            size_t n = fread(a, 1, sizeof a, incoming);
            if (fread(b, 1, sizeof b, active) != n || memcmp(a, b, n))
                break;
            if (n < sizeof a) {
                equal = feof(incoming) && feof(active) &&
                        !ferror(incoming) && !ferror(active);
                break;
            }
        }
    }
    if (incoming) fclose(incoming);
    if (active) fclose(active);
    return equal;
}

plc_file_result_t plc_file_prepare(void)
{
    if (failed)
        return PLC_FILE_ERROR;
    if (!stream && !staged_id[0])
        return PLC_FILE_IDLE;
    if (!stream || !staged_id[0])
        return PLC_FILE_INCOMPLETE;
    int rc = fclose(stream);
    stream = NULL;
    if (rc)
        return PLC_FILE_ERROR;

    /* Do not replace a loaded library, including on case-insensitive hosts. */
    char active[33];
    get_last_md5(active);
    unsigned i = 0;
    while (i < 32 && tolower((unsigned char)active[i]) ==
                     tolower((unsigned char)staged_id[i]))
        ++i;
    if (i != 32)
        return PLC_FILE_READY;
    char filename[40];
    snprintf(filename, sizeof filename, "%s%s", active, pal_lib_ext());
    return same_image(filename) ? PLC_FILE_IDENTICAL : PLC_FILE_ERROR;
}

bool plc_file_stage(char filename[40])
{
    if (stream || !staged_bin || !staged_id[0] || failed)
        return false;
    snprintf(filename, 40, "%s%s", staged_id, pal_lib_ext());
    if (pal_rename(STAGED_BIN, filename) != PAL_OK)
        return false;
    staged_bin = false;
    strcpy(staged_name, filename);
    return true;
}

bool plc_file_commit(void)
{
    if (!staged_name[0])
        return false;
    FILE *f = fopen(STAGED_ID, "wb");
    if (!f)
        return false;
    bool written = fwrite(staged_id, 1, 32, f) == 32;
    if (fclose(f) || !written || pal_rename(STAGED_ID, APP_ID_FILE) != PAL_OK)
        return false;
    staged_name[0] = staged_id[0] = 0;
    return true;
}

void plc_file_abort(void)
{
    if (stream)
        fclose(stream);
    stream = NULL;
    if (staged_name[0]) {
        pal_remove(staged_name);
        pal_remove(STAGED_ID);
    }
    if (staged_bin)
        pal_remove(STAGED_BIN);
    staged_name[0] = staged_id[0] = 0;
    failed = staged_bin = false;
}

/* Attachments are independent transactions. Keep the previous file intact
 * until the declared bytes have arrived and the buffered writes have closed. */
static struct {
    FILE *file;
    char *target, *part;
    uint32_t length, remaining, block_size, blocks, received, next;
} tx;

void plc_tx_file_abort(void)
{
    if (tx.file) {
        fclose(tx.file);
        pal_remove(tx.part);
    }
    free(tx.target);
    memset(&tx, 0, sizeof tx);
}

void plc_tx_file_begin(const char *name, uint32_t capacity, int32_t length,
                       uint32_t block_size)
{
    static const char suffix[] = ".plc-part";
    plc_tx_file_abort();
    if (length < 0 || !block_size || !capacity || !name[0])
        return;
    const char *end = memchr(name, 0, capacity);
    size_t n = end ? (size_t)(end - name) : capacity;
    tx.target = malloc(n + 1 + n + sizeof suffix);
    if (!tx.target)
        return;
    memcpy(tx.target, name, n);
    tx.target[n] = 0;
    tx.part = tx.target + n + 1;
    memcpy(tx.part, name, n);
    memcpy(tx.part + n, suffix, sizeof suffix);
    tx.file = fopen(tx.part, "wbx");
    if (!tx.file) {
        plc_tx_file_abort();
        return;
    }
    tx.length = tx.remaining = (uint32_t)length;
    tx.block_size = block_size;
    tx.blocks = tx.remaining / block_size + (tx.remaining % block_size != 0);
}

void plc_tx_file_count(uint32_t blocks)
{
    if (tx.file && blocks != tx.blocks)
        plc_tx_file_abort();
}

void plc_write_tx_file(uint32_t number, const void *buffer)
{
    if (!tx.file)
        return;
    /* Accept zero- and one-based sequences independently for each file. */
    if (!tx.received && number == 1)
        tx.next = 1;
    uint32_t n = tx.remaining < tx.block_size ? tx.remaining : tx.block_size;
    if (!n || number != tx.next || fwrite(buffer, 1, n, tx.file) != n) {
        plc_tx_file_abort();
        return;
    }
    ++tx.next;
    ++tx.received;
    tx.remaining -= n;
}

bool plc_tx_file_finish(void)
{
    if (!tx.file || tx.remaining || tx.received != tx.blocks) {
        plc_tx_file_abort();
        return false;
    }
    bool written = fflush(tx.file) == 0 && !ferror(tx.file) &&
                   ftell(tx.file) == (long)tx.length;
    int rc = fclose(tx.file);
    tx.file = NULL;
    bool ok = written && rc == 0 && pal_rename(tx.part, tx.target) == PAL_OK;
    if (!ok)
        pal_remove(tx.part);
    plc_tx_file_abort();
    return ok;
}
