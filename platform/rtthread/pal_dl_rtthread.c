#include <plc/pal/pal_dl.h>

/*
 * RT-Thread backend: there is no dynamic loader, so pal_dl_open() resolves
 * the requested library name against a compile time registry of statically
 * linked PLC applications.
 *
 * A generated PLC application registers itself with:
 *
 *   PLC_RT_DL_REGISTER("userapp", &plc_app_abi);
 *
 * which is expanded by the PLC_RT_DL_ENTRY() macro below.
 */

#include <rtthread.h>
#include <string.h>

typedef struct
{
    const char *name;
    void       *abi;
} _dl_entry_t;

#define PLC_RT_DL_ENTRY(nm, abi)   { nm, (void *)(abi) }

/* Extend this table with every statically linked user application. */
static const _dl_entry_t _dl_registry[] =
{
    PLC_RT_DL_ENTRY("userapp", &plc_app_default),
};

int pal_dl_open(pal_dl_t *lib, const char *filename)
{
    uint32_t i;
    char     base[64];
    const char *p;

    if (lib == NULL || filename == NULL)
    {
        return PAL_FAIL;
    }

    /* Strip directory and extension: "/data/userapp.so" -> "userapp" */
    p = strrchr(filename, '/');
    p = (p != NULL) ? (p + 1) : filename;
    strncpy(base, p, sizeof(base) - 1);
    base[sizeof(base) - 1] = 0;
    p = strrchr(base, '.');
    if (p != NULL)
    {
        *(char *)p = 0;
    }

    for (i = 0; i < sizeof(_dl_registry) / sizeof(_dl_registry[0]); i++)
    {
        if (strcmp(_dl_registry[i].name, base) == 0)
        {
            lib->handle = _dl_registry[i].abi;
            return PAL_OK;
        }
    }
    return PAL_FAIL;
}

void *pal_dl_sym(pal_dl_t *lib, const char *symbol)
{
    /* The registry stores the ABI pointer directly, so any symbol request
     * returns the same entry. */
    (void)symbol;
    if (lib == NULL)
    {
        return NULL;
    }
    return lib->handle;
}

void pal_dl_close(pal_dl_t *lib)
{
    if (lib != NULL)
    {
        lib->handle = NULL;
    }
}

const char *pal_dl_error(void)
{
    return "application not linked into the image";
}
