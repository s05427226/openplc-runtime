#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>

#if defined(_WIN32) || defined(__MINGW32__)
#include <windows.h>

static LARGE_INTEGER _win_freq;
static int _win_init = 0;

unsigned long long get_system_milliseconds()
{
    if (!_win_init) {
        QueryPerformanceFrequency(&_win_freq);
        _win_init = 1;
    }
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    return (unsigned long long)(counter.QuadPart * 1000.0 / _win_freq.QuadPart);
}
#else
struct timespec;
unsigned long long get_system_milliseconds()
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);

    unsigned long long milliseconds = ts.tv_sec * 1000 + ts.tv_nsec / 1000000;

    return milliseconds;
}
#endif
