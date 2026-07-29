#ifdef _WIN32
#include <windows.h>
#include <stdio.h>
#else
#include <dlfcn.h>
#include <stdio.h>
#include <unistd.h>
#include <stdint.h>
#endif

#include "plc_diag.h"
#include "plc_file.h"

#ifndef _WIN32
void *handle = NULL;
#else
HINSTANCE handle = (HINSTANCE)0;
#endif

void *get_entry()
{
    char filename[40];
    get_so_file(filename);

#ifndef _WIN32
    void *(*entry)();
    handle = dlopen(filename, RTLD_NOW);
    if(!handle)
    {
        fprintf(stderr, "%s\n", dlerror());
        set_plc_diag_flag(PLC_DIAG_ERR_INVALID, 1);
        return NULL;
    }

    entry = dlsym(handle, "__entry");
    char *error = NULL;
    if ((error = dlerror()) != NULL) {
        fprintf(stderr, "%s\n", error);
        set_plc_diag_flag(PLC_DIAG_ERR_INVALID, 1);
        return NULL;
    }

    set_plc_diag_flag(PLC_DIAG_ERR_INVALID, 0);

    return entry();
#else
    handle = LoadLibraryA(filename);

    if (handle == NULL)
    {
        printf("Failed to load library: %ld\n", GetLastError());
        set_plc_diag_flag(PLC_DIAG_ERR_INVALID, 1);
        return NULL;
    }

    if (handle != NULL) {
        void *(*entry_fn)(void);
        FARPROC fnProc = GetProcAddress(handle, "__entry");
        if (fnProc == NULL) {
            set_plc_diag_flag(PLC_DIAG_ERR_INVALID, 1);
            return NULL;
        }
        entry_fn = (void *(*)(void))fnProc;

        set_plc_diag_flag(PLC_DIAG_ERR_INVALID, 0);
        return entry_fn();
    }

    return NULL;
#endif
}

void removeEntry()
{
    if(!handle)
        return;

#ifndef _WIN32
    dlclose(handle);
#else
    FreeLibrary(handle);
#endif
}
