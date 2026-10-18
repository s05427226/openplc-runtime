/*
 * Example hand-written C module for the plc-rte program debugger.
 *
 * Compiled with -finstrument-functions, so every non-static function below
 * appears in the C function breakpoint table (plc_dbg_cfuncs.c, generated
 * from nm output at build time) and can carry a breakpoint from the debugger
 * client.
 */

#include <stdint.h>
#include "POUS.h"

/* Scale an INT by gain/100, saturating at 32767.
 *
 * Implements the bodiless FUNCTION scale_value declared in counter.st: iec2c
 * emits only the prototype (also in POUS.h, included above so the signature
 * always matches) and the generated ST code calls this C symbol. matiec
 * uppercases ST identifiers, hence SCALE_VALUE. */
INT SCALE_VALUE(INT VALUE, INT GAIN)
{
    int32_t scaled = (int32_t)VALUE * (int32_t)GAIN / 100;

    if (scaled > 32767)
        scaled = 32767;
    if (scaled < -32768)
        scaled = -32768;
    return (INT)scaled;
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
