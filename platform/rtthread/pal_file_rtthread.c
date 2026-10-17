#include <plc/pal/pal_file.h>

/*
 * RT-Thread backend: DFS (Device File System).
 */

#include <rtthread.h>
#include <dfs_posix.h>

const char *pal_lib_ext(void)
{
    return ".rbl"; /* RT-Thread binary library */
}

int pal_ftruncate(FILE *fp, long len)
{
    if (fp == NULL)
    {
        return PAL_FAIL;
    }
    fflush(fp);
    return (ftruncate(fileno(fp), (off_t)len) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_mkdir(const char *path)
{
    return (mkdir(path, 0755) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_remove(const char *path)
{
    return (unlink(path) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_rename(const char *from, const char *to)
{
    return (rename(from, to) == 0) ? PAL_OK : PAL_FAIL;
}
