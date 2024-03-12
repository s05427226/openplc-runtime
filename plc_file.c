#include <plc_file.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>

#define BUFFER_LEN 4

#ifdef WIN32
#define LIB_EXT ".dll"
#else
#define LIB_EXT ".so"
#endif

FILE *g_tmpBinFile = NULL;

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

    if(remove("example" LIB_EXT)!= 0)
        printf("Error remove file: %s\n", strerror(errno));
    else
        printf("File remove successfully\n");

    if(rename("tmp.bin", "example"LIB_EXT) != 0)
        printf("Error renaming file: %s\n", strerror(errno));
    else
        printf("File renamed successfully\n");
}

void save_last_md5(char *md5)
{
    FILE *fd = fopen("lasttransferedPLC.md5", "w");
    if (fd == NULL)
    {
        printf("can't open lasttransferedPLC.md5\n");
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
        printf("can't open lasttransferedPLC.md5\n");
        return;
    }
    fread(md5, sizeof(char), 32, fd);
    fclose(fd);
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
