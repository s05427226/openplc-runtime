#ifdef WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

void *getEntry()
{
#ifndef WIN32
    void *handle = dlopen("libexample.so", RTLD_LAZY);
    void *abi = (void *)dlsym(handle, "__entry");
    return abi;
#else
    HINSTANCE hDLL = LoadLibraryExA("example.dll", NULL, DONT_RESOLVE_DLL_REFERENCES);

    if (hDLL == NULL)
    {
        DWORD error = GetLastError();
        LPVOID lpMsgBuf;
        FormatMessage(
            FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM,
            NULL,
            error,
            MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
            (LPTSTR)&lpMsgBuf,
            0, NULL);
        printf("Failed to load library: %d\n", error, (LPCTSTR)lpMsgBuf);
        LocalFree(lpMsgBuf);
        return 1;
    }

    if (hDLL != NULL) {
        void *abi = (void *)GetProcAddress(hDLL, "__entry");
        return abi;
    }
#endif

    return NULL;
}
