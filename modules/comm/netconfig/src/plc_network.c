#include "plc/plc_network.h"

#include <string.h>

int set_network(const char *ethname, int32_t ip, int32_t mask, int32_t gw)
{
    char tmp[50]={0};
    char strIP[16]={0};
    char strNetMask[16]={0};
    char strGateWay[16]={0};
    char MacAdd[20] = {"00:AA:BB:CC:11:22"};
    char MacHead[20] = {"00:AA:BB:CC"};

    int ipaddr[4]={0};
    int maskaddr[4]={0};
    int gwaddr[4]={0};

    UNPACK_IP(ipaddr, ip);
    UNPACK_IP(maskaddr, mask);
    UNPACK_IP(gwaddr, gw);

    memset(tmp, 0, sizeof(tmp));
    sprintf(tmp, "ifconfig %s down", ethname);
    if(system(tmp)==-1)
    {
        printf("%s error\n", tmp);
        return -1;
    }

    //set mac address
    if(ip)
    {
        MakeMacAddByLast2Word(MacAdd, MacHead, ipaddr[2], ipaddr[3]);
        memset(tmp, 0, sizeof(tmp));
        sprintf(tmp,"ifconfig %s hw ether %s", ethname, MacAdd);
        if(system(tmp)==-1)
        {
            printf("%s error\n", tmp);
            goto out;
        }
    }

    //set ip address
    MakeNetString(strIP, ipaddr[0], ipaddr[1], ipaddr[2], ipaddr[3]);
    MakeNetString(strNetMask, maskaddr[0], maskaddr[1], maskaddr[2], maskaddr[3]);
    memset(tmp, 0, sizeof(tmp));
    sprintf(tmp,"ifconfig %s %s netmask %s", ethname, strIP, strNetMask);
    if(system(tmp)==-1)
    {
        printf("%s error\n", tmp);
        goto out;
    }

    if(gw)
    {
        //set gateway
        MakeNetString(strGateWay, gwaddr[0], gwaddr[1], gwaddr[2], gwaddr[3]);
        memset(tmp, 0, sizeof(tmp));
        sprintf(tmp, "route add default gw %s", strGateWay);
        if(system(tmp)==-1)
        {
            printf("%s error\n", tmp);
            goto out;
        }
    }

out:
    memset(tmp, 0, sizeof(tmp));
    sprintf(tmp,"ifconfig %s up", ethname);
    if(system(tmp)==-1)
    {
        printf("%s error\n", tmp);
        return -1;
    }

    return 0;
}
