#include <plc/pal/pal_dl.h>
#include <plc/pal/pal_static.h>
#include <string.h>

#ifndef PLC_STATIC_APPS
/* A firmware build without an application must stay stopped. */
const pal_static_app_t plc_static_apps[] = {{0}};
#endif

int pal_dl_open(pal_dl_t *lib, const char *filename)
{
    if (!lib || !filename)
        return PAL_FAIL;
    const char *base = strrchr(filename, '/');
    base = base ? base + 1 : filename;
    const char *ext = strrchr(base, '.');
    size_t len = ext ? (size_t)(ext - base) : strlen(base);
    for (const pal_static_app_t *app = plc_static_apps; app->name; ++app) {
        if (app->entry && len && strlen(app->name) == len &&
            memcmp(app->name, base, len) == 0) {
            lib->handle = (void *)app;
            return PAL_OK;
        }
    }
    return PAL_FAIL;
}

void *pal_dl_sym(pal_dl_t *lib, const char *symbol)
{
    if (!lib || !lib->handle || !symbol)
        return NULL;
    const pal_static_app_t *app = lib->handle;
    if (strcmp(symbol, "__entry") == 0)
        return (void *)app->entry;
    if (strcmp(symbol, "common_ticktime__") == 0)
        return (void *)app->period_ns;
    if (strcmp(symbol, "plc_scan_time__") == 0)
        return app->scan_time;
    return NULL;
}

void pal_dl_close(pal_dl_t *lib)
{
    if (lib)
        lib->handle = NULL;
}

const char *pal_dl_error(void)
{
    return "Application or symbol absent from the static registry";
}
