#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>

unsigned long long get_system_milliseconds()
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);

    unsigned long long milliseconds = ts.tv_sec * 1000 + ts.tv_nsec / 1000000;

    return milliseconds;
}
