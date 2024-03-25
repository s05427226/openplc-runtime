#ifndef _PLC_NETWORK_H_
#define _PLC_NETWORK_H_

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>


#define MakeNetString(buf, ip1, ip2, ip3, ip4)              sprintf(buf, "%d.%d.%d.%d", ip1, ip2, ip3, ip4)
#define MakeMacAddByLast2Word(buf, buf0, add1, add2)        sprintf(buf, "%s:%0x:%0x", buf0, add1, add2)

#define MAKE_IP(ip1, ip2, ip3, ip4) ((ip1 << 24) | (ip2 << 16) | (ip3 << 8) | (ip4 << 0))
#define UNPACK_IP(ips, ip) ips[0] = (ip >> 24) & 0xFF; ips[1] = (ip >> 16) & 0xFF; ips[2] = (ip >> 8) & 0xFF; ips[3] = (ip >> 0) & 0xFF;

extern int set_network(const char *ethname, int32_t ip, int32_t mask, int32_t gw);


#endif /* _PLC_NETWORK_H_ */
