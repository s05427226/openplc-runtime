#include <plc/pal/pal.h>

#include <plc/plc_diag.h>
#include <plc_file.h>

/*
 * PLC application loader.
 *
 * The downloaded PLC application is a shared library; this module loads it
 * and returns its __entry() result (a plc_app_abi_t *). The actual loading
 * mechanism (dlopen / LoadLibrary / static registry on RT-Thread) is
 * completely hidden behind the PAL, so this file is platform independent.
 */

static pal_dl_t plc_app_lib;

void *get_entry()
{
    char filename[40];
    void *(*entry_fn)(void);

    get_so_file(filename);

    if (pal_dl_open(&plc_app_lib, filename) != PAL_OK)
    {
        fprintf(stderr, "%s\n", pal_dl_error());
        set_plc_diag_flag(PLC_DIAG_ERR_INVALID, 1);
        return NULL;
    }

    entry_fn = (void *(*)(void))pal_dl_sym(&plc_app_lib, "__entry");
    if (entry_fn == NULL)
    {
        set_plc_diag_flag(PLC_DIAG_ERR_INVALID, 1);
        return NULL;
    }

    set_plc_diag_flag(PLC_DIAG_ERR_INVALID, 0);

    return entry_fn();
}

void removeEntry()
{
    if (plc_app_lib.handle == NULL)
        return;

    pal_dl_close(&plc_app_lib);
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
