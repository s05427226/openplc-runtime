#include <plc_file.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>

#define BUFFER_LEN 4

#ifdef WIN32
#define LIB_EXT ".dll"
#else
#define LIB_EXT ".so"
#endif

static FILE *g_tmpBinFile = NULL;
static char last_so_file[40] = {0};

int plc_file_init(void)
{
    if(g_tmpBinFile)
        return 0;

    g_tmpBinFile = fopen("tmp.bin", "wb");
    if (g_tmpBinFile == NULL)
    {
        printf("can't open tmp.bin\n");
        return -1;
    }

    return 0;
}

void plc_write_file(uint32_t *buffer, uint32_t len)
{
    if (g_tmpBinFile)
        fwrite(buffer, len, 1, g_tmpBinFile);
}

void plc_write_addition(uint32_t *buffer)
{
    if (g_tmpBinFile)
        fwrite(buffer, sizeof(uint64_t), 1, g_tmpBinFile);
}

void plc_read_addition(uint32_t num, uint64_t *data)
{
    (void) num;
    if (g_tmpBinFile) {
        int result = fseek(g_tmpBinFile, -4L, SEEK_END);
        if (result != 0)
            fread(data, sizeof(char), 4, g_tmpBinFile);
    }
}

extern void removeEntry();

void plc_file_deinit()
{
    if(g_tmpBinFile)
    {
        fclose(g_tmpBinFile);
        g_tmpBinFile = NULL;
    }

    removeEntry();

    char filename[40];
    get_last_so_file(filename);

    if(remove(filename)!= 0)
        printf("Remove %s file failed: %s\n", filename, strerror(errno));
    else
        printf("Remove %s file successfully\n", filename);

    get_so_file(filename);
    if(rename("tmp.bin", filename) != 0)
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
    strcat(filename, LIB_EXT);
}

void get_last_so_file(char *filename)
{
    strcpy(filename, last_so_file);
    if(strlen(filename) == 0)
        strcat(filename, "userapp"LIB_EXT);
}

static FILE *g_txtFile = NULL;
int plc_txt_file_init(char *filename)
{
    if(g_txtFile)
        return 0;

    g_txtFile = fopen(filename, "w");
    if (g_txtFile == NULL)
    {
        printf("can't open %s, error:%s\n", filename, strerror(errno));
        return -1;
    }

    return 0;
}

void plc_txt_file_deinit()
{
    if(g_txtFile)
    {
        fclose(g_txtFile);
        g_txtFile = NULL;
    }
}

void plc_write_txt_file(char *buffer, uint32_t len)
{
    if (g_txtFile)
    {
        uint32_t min = strlen(buffer);
        min = min < len ? min : len;
        fwrite(buffer, min, 1, g_txtFile);
    }
}
