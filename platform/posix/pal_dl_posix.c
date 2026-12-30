#include <plc/pal/pal_dl.h>

#include <dlfcn.h>
#include <stddef.h>

int pal_dl_open(pal_dl_t *lib, const char *filename)
{
    void *h;

    if (lib == NULL || filename == NULL)
    {
        return PAL_FAIL;
    }
    h = dlopen(filename, RTLD_NOW);
    if (h == NULL)
    {
        return PAL_FAIL;
    }
    lib->handle = h;
    return PAL_OK;
}

void *pal_dl_sym(pal_dl_t *lib, const char *symbol)
{
    if (lib == NULL || lib->handle == NULL)
    {
        return NULL;
    }
    return dlsym(lib->handle, symbol);
}

void pal_dl_close(pal_dl_t *lib)
{
    if (lib != NULL && lib->handle != NULL)
    {
        dlclose(lib->handle);
        lib->handle = NULL;
    }
}

const char *pal_dl_error(void)
{
    const char *e = dlerror();

    return (e != NULL) ? e : "no dynamic loader error";
}
