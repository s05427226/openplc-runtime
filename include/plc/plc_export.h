#ifndef _PLC_EXPORT_H_
#define _PLC_EXPORT_H_

/*
 * Symbol visibility.
 *
 * This is the one and only place in the project where a platform specific
 * preprocessor branch is allowed to define *linkage*: on Windows symbols
 * must be exported explicitly, on ELF platforms the visibility attribute is
 * used. It has nothing to do with the PAL (which is about behaviour), which
 * is why it lives in include/plc and not in platform/.
 */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef _WIN32
#define PUBLIC      __declspec(dllexport)
#define PUBLIC_DATA __declspec(dllexport)
#else
#define PUBLIC      __attribute__((visibility("default")))
#define PUBLIC_DATA extern
#endif

#define PRIVATE static

#ifdef __cplusplus
}
#endif

#endif /* _PLC_EXPORT_H_ */
