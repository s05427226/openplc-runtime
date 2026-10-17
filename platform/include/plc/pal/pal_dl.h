#ifndef _PLC_PAL_DL_H_
#define _PLC_PAL_DL_H_

#include <plc/pal/pal_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PAL dynamic library loading.
 *
 * The PLC user application is downloaded as a shared object and loaded at
 * runtime: dlopen() on POSIX, LoadLibrary() on Windows. RT-Thread has no
 * dynamic loader, so the rtthread backend provides a static registry
 * (pal_dl_open() resolves "name" against a compile time list) which keeps
 * every caller unchanged.
 */

typedef struct
{
    void *handle;
} pal_dl_t;

/* Load a library. Returns PAL_OK / PAL_FAIL. */
int pal_dl_open(pal_dl_t *lib, const char *filename);

/* Resolve a symbol. Returns NULL when not found. */
void *pal_dl_sym(pal_dl_t *lib, const char *symbol);

/* Unload a library. */
void pal_dl_close(pal_dl_t *lib);

/* Last error message from the loader (static buffer, do not free). */
const char *pal_dl_error(void);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_PAL_DL_H_ */
