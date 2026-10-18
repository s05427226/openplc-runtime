/*
 * Example hand-written C module for the plc-rte program debugger.
 *
 * Compiled with -finstrument-functions, so every non-static function below
 * appears in the C function breakpoint table (plc_dbg_cfuncs.c, generated
 * from nm output at build time) and can carry a breakpoint from the debugger
 * client.
 */

#include <stdint.h>

/* Scale an INT by gain/100, saturating at 32767. */
int32_t scale_value(int32_t value, int32_t gain)
{
    int32_t scaled = value * gain / 100;

    if (scaled > 32767)
        scaled = 32767;
    if (scaled < -32768)
        scaled = -32768;
    return scaled;
}

/* Simple moving average over a 4-sample ring buffer. */
int32_t filter_sample(int32_t sample)
{
    static int32_t hist[4];
    static uint8_t pos;
    static int32_t sum;

    sum -= hist[pos];
    hist[pos] = sample;
    sum += sample;
    pos = (pos + 1) % 4;
    return sum / 4;
}
