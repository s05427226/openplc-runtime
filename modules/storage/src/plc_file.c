#include <plc_file.h>

#include <plc/pal/pal.h>

#include <stdio.h>
#include <errno.h>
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

/* Only the debug connection writes the staging stream. The scan owner takes
 * it over when the connection waits for the result of DOWNLOAD_STATUS. */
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

bool plc_file_stage(char filename[40])
{
    if (!stream)
        return false;
    int rc = fclose(stream);
    stream = NULL;
    if (rc || failed || !staged_id[0])
        return false;

    /* Do not replace a loaded library, including on case-insensitive hosts. */
    char active[33];
    get_last_md5(active);
    unsigned i = 0;
    while (i < 32 && tolower((unsigned char)active[i]) ==
                     tolower((unsigned char)staged_id[i]))
        ++i;
    if (i == 32)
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

static FILE *g_binFile = NULL;
int plc_tx_file_init(char *filename)
{
    if(g_binFile)
        return 0;

    g_binFile = fopen(filename, "wb");
    if (g_binFile == NULL)
    {
        printf("can't open %s, error:%s\n", filename, strerror(errno));
        return -1;
    }

    return 0;
}

void plc_tx_file_deinit(int len)
{
    if(!g_binFile)
        return;

    fseek(g_binFile, 0, SEEK_END);
    long file_size = ftell(g_binFile);

    if(file_size > len)
    {
        int bytes_to_remove = file_size - len;

        fseek(g_binFile, -bytes_to_remove, SEEK_END);
        pal_ftruncate(g_binFile, ftell(g_binFile));
    }


    fclose(g_binFile);
    g_binFile = NULL;
}

void plc_write_tx_file(char *buffer, uint32_t len)
{
    if (g_binFile)
        fwrite(buffer, len, 1, g_binFile);
}
