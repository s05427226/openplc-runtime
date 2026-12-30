#include <plc/pal/pal_file.h>

#include <io.h>
#include <direct.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

const char *pal_lib_ext(void)
{
    return ".dll";
}

int pal_ftruncate(FILE *fp, long len)
{
    int fd;

    if (fp == NULL)
    {
        return PAL_FAIL;
    }
    fflush(fp);
    fd = _fileno(fp);
    if (fd < 0)
    {
        return PAL_FAIL;
    }
    return (_chsize(fd, len) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_mkdir(const char *path)
{
    return (_mkdir(path) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_remove(const char *path)
{
    return (remove(path) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_rename(const char *from, const char *to)
{
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) ? PAL_OK : PAL_FAIL;
}
