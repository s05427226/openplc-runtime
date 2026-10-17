#include <plc/ib/ib_can.h>

/*
 * Platform selection of the raw CAN backend.
 *
 * This is the single place that knows which controller driver to use, so the
 * drivers and the slave task stay platform neutral:
 *
 *   linux      SocketCAN, works with vcan0 so the whole protocol can be
 *              exercised on a development machine without hardware
 *   rt-thread  the RT-Thread CAN device driver
 *   otherwise  the in memory channel, used by the PC simulation and by the
 *              tests where both modules live in one process
 */

ib_can_if_t *ib_can_default_if(void)
{
#if defined(PLC_PLATFORM_linux)
    return ib_can_socketcan_if();
#elif defined(PLC_PLATFORM_rtthread)
    return ib_can_rtthread_if();
#else
    return ib_can_loopback_if();
#endif
}
