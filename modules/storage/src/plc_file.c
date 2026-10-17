#include <plc_file.h>

#include <plc/pal/pal.h>

#include <stdio.h>
#include <errno.h>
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

static FILE *g_prj_bin_file = NULL;
static char last_so_file[40] = {0};

int plc_file_init(void)
{
    if(g_prj_bin_file)
        return 0;

    g_prj_bin_file = fopen("tmp.bin", "wb");
    if (g_prj_bin_file == NULL)
    {
        printf("can't open tmp.bin\n");
        return -1;
    }

    return 0;
}

void plc_write_file(uint32_t *buffer, uint32_t len)
{
    if (g_prj_bin_file)
        fwrite(buffer, len, 1, g_prj_bin_file);
}

void plc_write_addition(uint32_t *buffer)
{
    if (g_prj_bin_file)
        fwrite(buffer, sizeof(uint64_t), 1, g_prj_bin_file);
}

void plc_read_addition(uint32_t num, uint64_t *data)
{
    (void) num;
    if (g_prj_bin_file) {
        int result = fseek(g_prj_bin_file, -4L, SEEK_END);
        if (result != 0)
            fread(data, sizeof(char), 4, g_prj_bin_file);
    }
}

extern void removeEntry();

void plc_file_deinit()
{
    if(g_prj_bin_file)
    {
        fclose(g_prj_bin_file);
        g_prj_bin_file = NULL;
    }

    removeEntry();

    char filename[40];
    get_last_so_file(filename);

    if(pal_remove(filename) != PAL_OK)
        printf("Remove %s file failed: %s\n", filename, strerror(errno));
    else
        printf("Remove %s file successfully\n", filename);

    get_so_file(filename);
    if(pal_rename("tmp.bin", filename) != PAL_OK)
        printf("Rename tmp.bin to %s failed, error msg: %s\n", filename, strerror(errno));
    else
        printf("Rename tmp.bin to %s successfully\n", filename);
}

void save_md5(char *md5)
{
    get_so_file(last_so_file);

    FILE *fd = fopen("lasttransferedPLC.md5", "w");
    if (fd == NULL)
    {
        printf("Can't open lasttransferedPLC.md5, error:str\n", strerror(errno));
        return;
    }

    fwrite(md5, sizeof(char), 32, fd);
    fclose(fd);
}

void get_last_md5(char *md5)
{
    FILE *fd = fopen("lasttransferedPLC.md5", "r");
    if (fd == NULL)
    {
        md5[0] = '\0';
        printf("can't open lasttransferedPLC.md5\n");
        return;
    }

    fread(md5, sizeof(char), 32, fd);
    md5[32] = '\0';
    fclose(fd);
}

void get_so_file(char *filename)
{
    get_last_md5(filename);
    if(strlen(filename) == 0)
        strcat(filename, "userapp");
    strcat(filename, pal_lib_ext());
}

void get_last_so_file(char *filename)
{
    strcpy(filename, last_so_file);
    if(strlen(filename) == 0)
    {
        strcpy(filename, "userapp");
        strcat(filename, pal_lib_ext());
    }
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
