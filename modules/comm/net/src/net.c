#include <plc/pal/pal.h>

#include "net.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef FALSE
#define FALSE 0
#endif

#ifndef TRUE
#define TRUE 1
#endif

/* Debug print, enabled with -DPLC_NET_DEBUG=1 */
#if defined(PLC_NET_DEBUG) && PLC_NET_DEBUG
#define DebugPrint(fmt, ...) printf(__FILE__ ":%d :" fmt "\n", __LINE__, ##__VA_ARGS__)
#else
#define DebugPrint(fmt, ...)
#endif

#define MULTICAST_TTL 10
#define RECV_BUF_SIZE 1024 * 16 /*16k*/

typedef struct tagIpHdr
{
    unsigned char version : 4;
    unsigned char headLen : 4;
    unsigned char tos;
    unsigned short totalLen;
    unsigned short offset;
    unsigned char ttl;
    unsigned char protocol;
    unsigned short checksum;
    unsigned int srcIp;
    unsigned int dstIp;
} IpHdr_t;

typedef struct tagIcmpHdr
{
    unsigned char type;
    unsigned char code;
    unsigned short checksum;
    unsigned short id;
    unsigned short seq;
} IcmpHdr_t;

/*---------------------------------------------------------------------------*/
/* Socket helpers                                                            */
/*---------------------------------------------------------------------------*/

PRIVATE int createSocket(int type)
{
    int fd = pal_sock_open(type);

    if (fd == PAL_SOCKET_INVALID)
    {
        DebugPrint("socket %d fail:%d", type, pal_sock_errno());
        return PAL_SOCKET_INVALID;
    }
    return fd;
}

PRIVATE int setSockOptReuseAddr(int fd)
{
    if (pal_sock_set_reuseaddr(fd) != PAL_OK)
    {
        DebugPrint("setsockopt REUSEADDR fail:%d", pal_sock_errno());
        return -1;
    }
    return 0;
}

PRIVATE int setSockOptBindIntf(int fd, char *pInfName)
{
    if (pInfName == NULL)
    {
        return 0;
    }
    if (pal_sock_bind_device(fd, pInfName) != PAL_OK)
    {
        DebugPrint("setsockopt bind device %s fail:%d", pInfName, pal_sock_errno());
        return -1;
    }
    return 0;
}

PUBLIC int SetSockOptBroadcast(int fd)
{
    if (pal_sock_set_broadcast(fd) != PAL_OK)
    {
        DebugPrint("setsockopt BROADCAST fail:%d", pal_sock_errno());
        return -1;
    }
    return 0;
}

PUBLIC int SetSockOptMulticast(int fd,
                               const char *pSrcAddr,
                               const char *pMultiAddr,
                               unsigned short port)
{
    (void)port;

    if (fd < 0)
    {
        return -1;
    }
    if (NULL == pMultiAddr)
    {
        return -2;
    }

    if (pal_sock_join_multicast(fd, pSrcAddr, pMultiAddr) != PAL_OK)
    {
        return -3;
    }

    if (NULL != pSrcAddr)
    {
        if (pal_sock_set_multicast_if(fd, pal_inet_addr(pSrcAddr)) != PAL_OK)
        {
            return -5;
        }
    }

    if (pal_sock_set_multicast_ttl(fd, MULTICAST_TTL) != PAL_OK)
    {
        return -6;
    }
    return 0;
}

PUBLIC int SetTcpNoDelay(int fd)
{
    if (pal_sock_set_nodelay(fd) != PAL_OK)
    {
        DebugPrint("setsockopt TCP_NODELAY fail:%d", pal_sock_errno());
        return -1;
    }
    return 0;
}

PUBLIC int SetSockSendBufSize(int fd, int size)
{
    if (pal_sock_set_sndbuf(fd, size) != PAL_OK)
    {
        return -1;
    }
    return 0;
}

PUBLIC int SetSockRecvBufSize(int fd, int size)
{
    if (pal_sock_set_rcvbuf(fd, size) != PAL_OK)
    {
        return -1;
    }
    return 0;
}

PUBLIC int SetSockSendTimeout(int fd, int timeMs)
{
    if (pal_sock_set_sndtimeo_ms(fd, (uint32_t)timeMs) != PAL_OK)
    {
        return -1;
    }
    return 0;
}

PUBLIC int SetSockRecvTimeout(int fd, int timeMs)
{
    if (pal_sock_set_rcvtimeo_ms(fd, (uint32_t)timeMs) != PAL_OK)
    {
        return -1;
    }
    return 0;
}

PRIVATE int createUdpSocket(char *pInfName, char *pSrcAddr, unsigned short port, int reuseAddr)
{
    pal_sockaddr_t srcAddr;
    int            ret = 0;
    int            fd;

    fd = createSocket(PAL_SOCK_DGRAM);
    if (fd == PAL_SOCKET_INVALID)
    {
        return -1;
    }

    if (reuseAddr)
    {
        ret = setSockOptReuseAddr(fd);
        if (0 != ret)
        {
            ret = -2;
            goto err;
        }
    }

    if (NULL != pInfName)
    {
        ret = setSockOptBindIntf(fd, pInfName);
        if (0 != ret)
        {
            ret = -3;
            goto err;
        }
    }

    srcAddr.addr = (NULL == pSrcAddr) ? (pal_in_addr_t)0 : pal_inet_addr(pSrcAddr);
    srcAddr.port = pal_htons(port);

    if (pal_sock_bind(fd, &srcAddr) != PAL_OK)
    {
        DebugPrint("bind fail:%d", pal_sock_errno());
        ret = -4;
        goto err;
    }
    return fd;
err:
    pal_sock_close(fd);
    return ret;
}

PUBLIC int CreateUdpInfSocket(char *pInfName, unsigned short port)
{
    return createUdpSocket(pInfName, NULL, port, FALSE);
}

PUBLIC int CreateUdpSocket(char *pSrcAddr, unsigned short port)
{
    return createUdpSocket(NULL, pSrcAddr, port, FALSE);
}

PUBLIC int CreateBroadcastSocket(char *pSrcAddr, unsigned short port)
{
    int fd;

    fd = CreateUdpSocket(pSrcAddr, port);
    if (fd < 0)
    {
        return -1;
    }

    if (SetSockOptBroadcast(fd) != 0)
    {
        pal_sock_close(fd);
        return -2;
    }
    return fd;
}

PUBLIC int CreateMulticaseSocket(char *pSrcAddr,
                                 const char *pMultiAddr,
                                 unsigned short port,
                                 int reuseAddr)
{
    int fd;

    fd = createUdpSocket(NULL, pSrcAddr, port, reuseAddr);
    if (fd < 0)
    {
        return -1;
    }

    if (SetSockOptMulticast(fd, pSrcAddr, pMultiAddr, port) != 0)
    {
        pal_sock_close(fd);
        return -2;
    }
    return fd;
}

PUBLIC int CreateTcpSvrSocket(char *srcaddr, unsigned short port)
{
    pal_sockaddr_t tcpsvr_addr;
    int            fd;

    pal_sock_init();

    fd = createSocket(PAL_SOCK_STREAM);
    if (fd == PAL_SOCKET_INVALID)
    {
        return PAL_SOCKET_INVALID;
    }

    setSockOptReuseAddr(fd);
    pal_sock_set_rcvtimeo_ms(fd, 1000);

    tcpsvr_addr.addr = (NULL == srcaddr) ? (pal_in_addr_t)0 : pal_inet_addr(srcaddr);
    tcpsvr_addr.port = pal_htons(port);

    if (pal_sock_bind(fd, &tcpsvr_addr) != PAL_OK)
    {
        pal_sock_close(fd);
        DebugPrint("bind fail");
        return PAL_SOCKET_INVALID;
    }

    if (pal_sock_listen(fd, 1) != PAL_OK)
    {
        pal_sock_close(fd);
        DebugPrint("listen fail");
        return PAL_SOCKET_INVALID;
    }

    return fd;
}

PUBLIC int CreateTcpClientSocket(char *remote_addr, unsigned short remote_port)
{
    pal_sockaddr_t tcpsvr_addr;
    int            fd;

    pal_sock_init();

    fd = createSocket(PAL_SOCK_STREAM);
    if (fd == PAL_SOCKET_INVALID)
    {
        goto end;
    }

    tcpsvr_addr.addr = (remote_addr == NULL) ? pal_inet_addr("127.0.0.1")
                                             : pal_inet_addr(remote_addr);
    tcpsvr_addr.port = pal_htons(remote_port);

    if (pal_sock_connect(fd, &tcpsvr_addr) != PAL_OK)
    {
        pal_sock_close(fd);
        fd = PAL_SOCKET_INVALID;
        DebugPrint("connect fail");
        goto end;
    }
end:
    return fd;
}

PUBLIC int SocketSetKeepAlive(int fd)
{
    return (pal_sock_set_keepalive(fd) == PAL_OK) ? 0 : -1;
}

/*---------------------------------------------------------------------------*/
/* ICMP ping                                                                */
/*---------------------------------------------------------------------------*/

PRIVATE int createIcmpSocket(char *pSrcAddr, unsigned short port)
{
    pal_sockaddr_t srcAddr;
    int            fd;

    fd = createSocket(PAL_SOCK_RAW);
    if (fd == PAL_SOCKET_INVALID)
    {
        return PAL_SOCKET_INVALID;
    }

    srcAddr.addr = (NULL == pSrcAddr) ? (pal_in_addr_t)0 : pal_inet_addr(pSrcAddr);
    srcAddr.port = pal_htons(port);

    if (pal_sock_bind(fd, &srcAddr) != PAL_OK)
    {
        pal_sock_close(fd);
        perror("icmp bind error");
        return PAL_SOCKET_INVALID;
    }
    return fd;
}

PRIVATE unsigned short calChecksum(unsigned short *buff, int size)
{
    unsigned int checksum = 0;

    while (size > 1) {
        checksum += *buff++;
        size -= 2;
    }

    if (size == 1) {
        checksum += *(unsigned char *) buff;
    }

    checksum = (checksum >> 16) + (checksum & 0xffff);
    checksum += (checksum >> 16);
    return (unsigned short) ~checksum;
}

PRIVATE void initIcmpPackage(IcmpHdr_t *pIcmpHdr, unsigned short seq)
{
    pIcmpHdr->type = 8;
    pIcmpHdr->code = 0;
    pIcmpHdr->id = (unsigned short) pal_get_pid();
    pIcmpHdr->checksum = 0;
    pIcmpHdr->seq = seq;
    pIcmpHdr->checksum = calChecksum((unsigned short *) pIcmpHdr, sizeof(IcmpHdr_t));
}

PUBLIC int Ping(char *pLocalAddr,
                char *pRemoteAddr,
                int totalTime /*seconds*/,
                int *pSendTimes,
                int *pRecvTimes)
{
    int             ret = 0;
    int             sRawSocket;
    pal_sockaddr_t  dstAddr;
    pal_sockaddr_t  srcAddr;
    pal_timeval_t   beginTimeval;
    pal_timeval_t   currTimeval;
    int             pingTime = 0;
    IcmpHdr_t       sendIcmp;
    IcmpHdr_t      *pRecvIcmp = NULL;
    unsigned char   recvBuf[1536];
    int             sendTimes = 0;
    int             recvTimes = 0;

    if ((NULL == pRemoteAddr) || (NULL == pSendTimes) || (NULL == pRecvTimes)) {
        return -1;
    }
    *pSendTimes = 0;
    *pRecvTimes = 0;

    sRawSocket = createIcmpSocket(pLocalAddr, 0);
    if (PAL_SOCKET_INVALID == sRawSocket) {
        return -2;
    }

    pal_sock_set_rcvtimeo_ms(sRawSocket, 1000);

    dstAddr.addr = pal_inet_addr(pRemoteAddr);
    dstAddr.port = 0;

    pal_gettimeofday(&beginTimeval, NULL);
    do {
        initIcmpPackage(&sendIcmp, sendTimes);

        ret = pal_sock_sendto(sRawSocket,
                              (const void *) &sendIcmp,
                              sizeof(IcmpHdr_t),
                              &dstAddr);
        if (-1 == ret) {
            DebugPrint("sendto fail: %d", pal_sock_errno());
            goto retry;
        }
        sendTimes++;

        ret = pal_sock_recvfrom(sRawSocket,
                                recvBuf,
                                sizeof(recvBuf),
                                &srcAddr);
        if ((-1 == ret) || (ret < (int)(sizeof(IcmpHdr_t) + sizeof(IpHdr_t)))) {
            DebugPrint("recvfrom fail: %d", pal_sock_errno());
            goto retry;
        }

        pRecvIcmp = (IcmpHdr_t *) (recvBuf + sizeof(IpHdr_t));
        if ((pRecvIcmp->type != 0) || (pRecvIcmp->id != sendIcmp.id)) {
            DebugPrint("type[%u] id[%u][%u]", pRecvIcmp->type, pRecvIcmp->id, sendIcmp.id);
            goto retry;
        }
        recvTimes++;
        DebugPrint("%d bytes from %s, icmp_seq=%d",
                   ret, "peer", pRecvIcmp->seq);

        pal_sleep_ms(900);

retry:
        pal_gettimeofday(&currTimeval, NULL);
        pingTime = (int)(currTimeval.tv_sec - beginTimeval.tv_sec);
    } while (pingTime <= totalTime);

    pal_sock_close(sRawSocket);
    *pSendTimes = sendTimes;
    *pRecvTimes = recvTimes;
    return 0;
}

/*---------------------------------------------------------------------------*/
/* Data transfer                                                            */
/*---------------------------------------------------------------------------*/

PUBLIC int UdpSendTo(int fd, void *pBuf, int len, int flags, char *dstIp, unsigned short port)
{
    pal_sockaddr_t dstAddr;

    dstAddr.addr = pal_inet_addr(dstIp);
    dstAddr.port = pal_htons(port);

    return pal_sock_sendto(fd, pBuf, (uint32_t)len, &dstAddr);
}

PUBLIC int UdpSend(int fd, void *pBuf, int len, int flags)
{
    (void)flags;
    return pal_sock_send(fd, pBuf, (uint32_t)len);
}

PUBLIC int TcpSend(int fd, void *pBuf, int len, int flags)
{
    (void)flags;
    return pal_sock_send(fd, pBuf, (uint32_t)len);
}

PUBLIC int UdpRecvFrom(int fd, void *pBuf, int bufsize, int flags, char *dstIp, unsigned short *port)
{
    pal_sockaddr_t from;
    int            n;

    (void)flags;
    n = pal_sock_recvfrom(fd, pBuf, (uint32_t)bufsize, &from);
    if (n < 0)
    {
        return n;
    }

    if (dstIp != NULL)
    {
        pal_inet_ntoa(from.addr, dstIp, 16);
    }
    if (port != NULL)
    {
        *port = pal_ntohs(from.port);
    }
    return n;
}

PUBLIC int UdpRecv(int fd, void *pBuf, int bufsize, int flags)
{
    (void)flags;
    return pal_sock_recv(fd, pBuf, (uint32_t)bufsize);
}

PUBLIC int TcpRecv(int fd, void *pBuf, int bufsize, int flags)
{
    (void)flags;
    return pal_sock_recv(fd, pBuf, (uint32_t)bufsize);
}

PUBLIC int MyAccept(int fd, void *addr, int *addrlen)
{
    (void)addrlen;
    return pal_sock_accept(fd, (pal_sockaddr_t *)addr);
}

int MyCloseSocket(int fd)
{
    return pal_sock_close(fd);
}
