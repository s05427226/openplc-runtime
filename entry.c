#ifdef WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#include <stdio.h>
#include <unistd.h>
#endif

#ifndef WIN32
void *handle = NULL;
#else
HINSTANCE handle = -1;
#endif

void *getEntry()
{
    void *(*entry)();

#ifndef WIN32
    handle = dlopen("example.so", RTLD_LAZY);
    if(!handle)
    {
        fprintf(stderr, "%s\n", dlerror());
        return NULL;
    }

    entry = dlsym(handle, "__entry");
    char *error = NULL;
    if ((error = dlerror()) != NULL) {
        fprintf(stderr, "%s\n", error);
        return NULL;
    }

    return entry();
#else
    handle = LoadLibraryA("example.dll");

    if (handle == NULL)
    {
        printf("Failed to load library: %ld\n", GetLastError());
        return NULL;
    }

    if (handle != NULL) {
        FARPROC fnProc = (void *)GetProcAddress(handle, "__entry");
        if (fnProc != NULL)
            return fnProc();
    }
#endif

    return NULL;
}

void removeEntry()
{
    if(!handle)
        return;

#ifndef WIN32
    dlclose(handle);
#else
    FreeLibrary(handle);
#endif
}
