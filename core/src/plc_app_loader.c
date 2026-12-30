#include <plc/pal/pal.h>

#include <plc_runtime.h>
#include <stdio.h>

/*
 * PLC application loader.
 *
 * The downloaded PLC application is a shared library; this module loads it
 * and returns its __entry() result (a plc_app_abi_t *). The actual loading
 * mechanism (dlopen / LoadLibrary / static registry on RT-Thread) is
 * completely hidden behind the PAL, so this file is platform independent.
 */

static pal_dl_t plc_app_lib;

plc_app_abi_t *get_entry(pal_dl_t *candidate, const char *filename)
{
    typedef plc_app_abi_t *(*entry_fn_t)(void);
#if defined(PLC_PLATFORM_linux) || defined(PLC_PLATFORM_posix)
    /* dlopen only looks in the download directory with an explicit path. */
    char path[48];
    snprintf(path, sizeof path, "./%s", filename);
    filename = path;
#endif
    if (pal_dl_open(candidate, filename) != PAL_OK)
        return NULL;
    entry_fn_t entry = (entry_fn_t)pal_dl_sym(candidate, "__entry");
    return entry ? entry() : NULL;
}

void plc_app_activate(pal_dl_t *candidate)
{
    pal_dl_t old = plc_app_lib;
    plc_app_lib = *candidate;
    candidate->handle = NULL;
    if (old.handle)
        pal_dl_close(&old);
}

/*
 * Resolve a symbol in the currently loaded application library.
 * Returns NULL when no library is loaded or the symbol is missing; callers
 * can use this to detect optional application features without relying on
 * the plc_app_abi_t layout (which may differ between ABI generations).
 */
void *get_app_sym(const char *name)
{
    if (plc_app_lib.handle == NULL)
        return NULL;

    return pal_dl_sym(&plc_app_lib, name);
}
