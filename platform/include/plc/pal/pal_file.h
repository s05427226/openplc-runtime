#ifndef _PLC_PAL_FILE_H_
#define _PLC_PAL_FILE_H_

#include <plc/pal/pal_types.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PAL file helpers - only the operations that genuinely differ between the
 * supported platforms are abstracted (shared library extension, truncate,
 * directory creation). Plain stdio works everywhere and is used as is.
 */

/* File name extension of a loadable PLC application (".dll" / ".so"). */
const char *pal_lib_ext(void);

/* Truncate an open file to exactly "len" bytes. Returns PAL_OK / PAL_FAIL. */
int pal_ftruncate(FILE *fp, long len);

/* Create a directory (recursively is NOT required). */
int pal_mkdir(const char *path);

/* Remove a file. Returns PAL_OK / PAL_FAIL. */
int pal_remove(const char *path);

/* Rename a file. Returns PAL_OK / PAL_FAIL. */
int pal_rename(const char *from, const char *to);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_PAL_FILE_H_ */
