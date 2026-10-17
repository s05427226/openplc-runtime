#include <plc/pal/pal_dl.h>

#include <stdio.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

int pal_dl_open(pal_dl_t *lib, const char *filename)
{
    HMODULE h;

    if (lib == NULL || filename == NULL)
    {
        return PAL_FAIL;
    }
    h = LoadLibraryA(filename);
    if (h == NULL)
    {
        return PAL_FAIL;
    }
    lib->handle = (void *)h;
    return PAL_OK;
}

void *pal_dl_sym(pal_dl_t *lib, const char *symbol)
{
    FARPROC p;

    if (lib == NULL || lib->handle == NULL)
    {
        return NULL;
    }
    p = GetProcAddress((HMODULE)lib->handle, symbol);
    return (void *)p;
}

void pal_dl_close(pal_dl_t *lib)
{
    if (lib != NULL && lib->handle != NULL)
    {
        FreeLibrary((HMODULE)lib->handle);
        lib->handle = NULL;
    }
}

const char *pal_dl_error(void)
{
    static char buf[128];

    sprintf(buf, "LoadLibrary failed with error %lu", (unsigned long)GetLastError());
    return buf;
}
