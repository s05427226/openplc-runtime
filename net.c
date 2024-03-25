#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "net.h"

#ifdef WIN32
// #include <mstcpip.h>
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#define closesocket(s) close(s)

#endif

#ifndef FALSE
#define FALSE 0
#endif

#ifndef TRUE
#define TRUE 1
#endif

#if Debug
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

#ifdef WIN32
#define SLEEP_SEC(seconds) \
    do { \
        Sleep(1000 * (seconds)); \
    } while (0)
#define SLEEP_MSEC(ms) \
    do { \
        Sleep((ms)); \
    } while (0)
#else
#define SLEEP_SEC(seconds) \
    do { \
        sleep(seconds); \
    } while (0)
#define SLEEP_MSEC(ms) \
    do { \
        usleep(1000 * (ms)); \
    } while (0)
#endif

#ifdef WIN32
#define InitSocketAddr(pstSockAddr, family, port, addr) \
    do { \
        (pstSockAddr)->sin_family = family; \
        (pstSockAddr)->sin_port = htons(port); \
        (pstSockAddr)->sin_addr.S_un.S_addr = (addr); \
    } while (0)
#else
#define InitSocketAddr(pstSockAddr, family, port, addr) \
    do { \
        (pstSockAddr)->sin_family = family; \
        (pstSockAddr)->sin_port = htons(port); \
        (pstSockAddr)->sin_addr.s_addr = (addr); \
    } while (0)

static inline int GetLastError(void)
{
    return errno;
}

static inline char *GetLastErrorStr(void)
{
    return strerror(errno);
}
#endif

#ifdef WIN32
PUBLIC int gettimeofday(struct timeval *tp, void *tzp)
{
    time_t clock;
    struct tm tm;
    SYSTEMTIME wtm;
    GetLocalTime(&wtm);
    tm.tm_year = wtm.wYear - 1900;
    tm.tm_mon = wtm.wMonth - 1;
    tm.tm_mday = wtm.wDay;
    tm.tm_hour = wtm.wHour;
    tm.tm_min = wtm.wMinute;
    tm.tm_sec = wtm.wSecond;
    tm.tm_isdst = -1;
    clock = mktime(&tm);
    tp->tv_sec = clock;
    tp->tv_usec = wtm.wMilliseconds * 1000;
    return (0);
}
#endif

PRIVATE int createSocket(int type)
{
    int socketFd = INVALID_SOCKET;

#ifdef WIN32
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif

    socketFd = socket(AF_INET, type, 0);
    if (socketFd < 0) {
        DebugPrint("socket %d fail:%d", type, GetLastError());
        return -1;
    }

    return socketFd;
}

PRIVATE int setSockOptReuseAddr(int fd)
{
    int ret = 0;
    int on = 1;

    ret = setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    if (-1 == ret) {
        DebugPrint("setsockopt REUSEADDR fail:%d", GetLastError());
        return -1;
    }
    return 0;
}

PRIVATE int setSockOptBindIntf(int fd, char *pInfName)
{
#ifndef WIN32
    int ret = 0;

    ret = setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, pInfName, strlen(pInfName));
    if (0 != ret) {
        DebugPrint("setsockopt %s fail:%d\r\n", pInfName, GetLastError());
        return -1;
    }
#endif
    return 0;
}

PUBLIC int SetSockOptBroadcast(int fd)
{
    int ret = 0;
    int broadcast = 1;

    ret = setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast));
    if (-1 == ret) {
        DebugPrint("setsockopt BROADCAST fail:%d", GetLastError());
        return -1;
    }
    return 0;
}

PUBLIC int SetSockOptMulticast(int fd,
                               const char *pSrcAddr,
                               const char *pMultiAddr,
                               unsigned short port)
{
    char loop;
    int ret = 0;
    struct ip_mreq ipmreq;
    char ttl = MULTICAST_TTL;
    unsigned long localAddr = INADDR_NONE;

    if (fd < 0) {
        return -1;
    }

    if (NULL == pMultiAddr) {
        return -2;
    }

    localAddr = ((NULL == pSrcAddr) ? htonl(INADDR_ANY) : inet_addr(pSrcAddr));

    ipmreq.imr_multiaddr.s_addr = inet_addr(pMultiAddr);
    ipmreq.imr_interface.s_addr = localAddr;
    ret = setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, (char *) &ipmreq, sizeof(struct ip_mreq));
    if (0 != ret) {
        return -3;
    }
#if 0

    loop = 0;
    ret = setsockopt(fd, IPPROTO_IP, IP_MULTICAST_LOOP, (char *)&loop, sizeof(char));
    if (0 != ret)
    {
        return -4;
    }
#endif
    if (NULL != pSrcAddr) {
        ret = setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF, (char *) &localAddr, sizeof(localAddr));
        if (0 != ret) {
            return -5;
        }
    }

    ret = setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, (char *) &ttl, sizeof(char));
    if (0 != ret) {
        return -6;
    }
    return 0;
}

PUBLIC int SetTcpNoDelay(int fd)
{
    int ret = 0;
    int on = 1;

    ret = setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
    if (-1 == ret) {
        DebugPrint("setsockopt TCP_NODELAY fail:%d", GetLastError());
        return -1;
    }
    return 0;
}

PUBLIC int SetSockSendBufSize(int fd, int size)
{
    int ret = 0;
    ret = setsockopt(fd, SOL_SOCKET, SO_SNDBUF, (void *) &size, sizeof(int));
    if (0 != ret) {
        return -1;
    }
    return 0;
}

PUBLIC int SetSockRecvBufSize(int fd, int size)
{
    int ret = 0;
    ret = setsockopt(fd, SOL_SOCKET, SO_RCVBUF, (void *) &size, sizeof(int));

    if (0 != ret) {
        return -1;
    }
    return 0;
}

PUBLIC int SetSockSendTimeout(int fd, int timeMs)
{
    int ret = 0;
    struct timeval timeOut;

    timeOut.tv_sec = timeMs / 1000;
    timeOut.tv_usec = (timeMs % 1000) * 1000;
    ret = setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, (void *) &timeOut, sizeof(struct timeval));
    if (0 != ret) {
        return -1;
    }
    return 0;
}

PUBLIC int SetSockRecvTimeout(int fd, int timeMs)
{
    int ret = 0;
    struct timeval timeOut;

    timeOut.tv_sec = timeMs / 1000;
    timeOut.tv_usec = (timeMs % 1000) * 1000;
    ret = setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (void *) &timeOut, sizeof(struct timeval));
    if (0 != ret) {
        return -1;
    }
    return 0;
}

PRIVATE int createUdpSocket(char *pInfName, char *pSrcAddr, unsigned short port, int reuseAddr)
{
    int ret = 0;
    struct sockaddr_in srcAddr;
    int socketFd = INVALID_SOCKET;

    socketFd = CreateUdpSocket(pSrcAddr, port);
    if (socketFd < 0) {
        return -1;
    }

    if (reuseAddr) {
        ret = setSockOptReuseAddr(socketFd);
        if (0 != ret) {
            ret = -2;
            goto err;
        }
    }

    if (NULL != pInfName) {
        ret = setSockOptBindIntf(socketFd, pInfName);
        if (0 != ret) {
            ret = -3;
            goto err;
        }
    }

    InitSocketAddr(&srcAddr,
                   AF_INET,
                   port,
                   ((NULL == pSrcAddr) ? htonl(INADDR_ANY) : inet_addr(pSrcAddr)));

    ret = bind(socketFd, (struct sockaddr *) &srcAddr, sizeof(srcAddr));
    if (0 != ret) {
        DebugPrint("bind fail:%d", GetLastError());
        ret = -4;
        goto err;
    }
    return socketFd;
err:
    closesocket(socketFd);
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
    int ret = 0;
    int socketFd = INVALID_SOCKET;

    socketFd = CreateUdpSocket(pSrcAddr, port);
    if (socketFd < 0) {
        return -1;
    }

    ret = SetSockOptBroadcast(socketFd);
    if (0 != ret) {
        closesocket(socketFd);
        return -2;
    }
    return socketFd;
}

PUBLIC int CreateMulticaseSocket(char *pSrcAddr,
                                 const char *pMultiAddr,
                                 unsigned short port,
                                 int reuseAddr)
{
    int ret = 0;
    int socketFd = INVALID_SOCKET;
    socketFd = createUdpSocket(NULL, pSrcAddr, port, reuseAddr);
    if (socketFd < 0) {
        return -1;
    }

    ret = SetSockOptMulticast(socketFd, pSrcAddr, pMultiAddr, port);
    if (0 != ret) {
        closesocket(socketFd);
        return -2;
    }
    return socketFd;
}

PUBLIC int CreateTcpSvrSocket(char *srcaddr, unsigned short port)
{
    int server_sockfd = INVALID_SOCKET;
    int len;
    struct sockaddr_in tcpsvr_addr;
    struct sockaddr_in remote_addr;
    unsigned long bindaddr = INADDR_NONE;
    int sin_size;

#ifdef WIN32
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif

    memset(&tcpsvr_addr, 0, sizeof(tcpsvr_addr));
    tcpsvr_addr.sin_family = AF_INET;
    tcpsvr_addr.sin_port = htons(port);
    bindaddr = ((NULL == srcaddr) ? htonl(INADDR_ANY) : inet_addr(srcaddr));
#ifdef WIN32
    tcpsvr_addr.sin_addr.S_un.S_addr = bindaddr;
#else //defined(linux)
    tcpsvr_addr.sin_addr.s_addr = bindaddr;
#endif

    if ((server_sockfd = socket(AF_INET, SOCK_STREAM, 0)) <= 0) {
        server_sockfd = INVALID_SOCKET;
    }

    setSockOptReuseAddr(server_sockfd);

#ifdef WIN32
    {
        int timeOut = 1000;
        setsockopt(sRawSocket, SOL_SOCKET, SO_RCVTIMEO, (char *) &timeOut, sizeof(int));
    }
#else
    {
        struct timeval timeOut;
        timeOut.tv_sec = 1;
        timeOut.tv_usec = 0;
        setsockopt(server_sockfd, SOL_SOCKET, SO_RCVTIMEO, (void *) &timeOut, sizeof(struct timeval));
    }
#endif

    if (bind(server_sockfd, (struct sockaddr *) &tcpsvr_addr, sizeof(struct sockaddr)) < 0) {
        closesocket(server_sockfd);
        server_sockfd = INVALID_SOCKET;
        DebugPrint("bind");
    }

    listen(server_sockfd, 1);
    return server_sockfd;
}

PUBLIC int CreateTcpClientSocket(char *remote_addr, unsigned short remote_port)
{
    int tSock = INVALID_SOCKET;
    struct sockaddr_in tcpsvr_addr;
    unsigned long bindaddr = INADDR_NONE;

#ifdef WIN32
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif

    memset(&tcpsvr_addr, 0, sizeof(tcpsvr_addr));
    tcpsvr_addr.sin_family = AF_INET;
    tcpsvr_addr.sin_port = htons(remote_port);
    bindaddr = (remote_addr == NULL) ? inet_addr("127.0.0.1") : inet_addr(remote_addr);
#ifdef WIN32
    tcpsvr_addr.sin_addr.S_un.S_addr = bindaddr;
#else //defined(linux)
    tcpsvr_addr.sin_addr.s_addr = bindaddr;
#endif
    if ((tSock = socket(AF_INET, SOCK_STREAM, 0)) <= 0) {
        DebugPrint("socket");
        tSock = INVALID_SOCKET;
        goto end;
    }
    if (connect(tSock, (struct sockaddr *) &tcpsvr_addr, sizeof(struct sockaddr)) < 0) {
        closesocket(tSock);
        tSock = INVALID_SOCKET;
        DebugPrint("connect");
        goto end;
    }
end:
    return tSock;
}

#ifdef WIN32
PUBLIC int SocketSetKeepAlive(int fd)
{
    int ret;
    int alive;
    struct tcp_keepalive kavars[1] = {
        1,
        10 * 1000, /* 10 seconds */
        5 * 1000   /* 5 seconds */
    };

    /* Set: use keepalive on fd */
    alive = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, (const char *) &alive, sizeof(alive)) != 0) {
        DebugPrint("Set keep alive error: %s.\n", strerror(errno));
        return -1;
    }
    if (WSAIoctl(fd, SIO_KEEPALIVE_VALS, kavars, sizeof(kavars), NULL, sizeof(int), &ret, NULL, NULL)
        != 0) {
        DebugPrint("Set keep alive error: %s.\n", strerror(WSAGetLastError()));
        return -1;
    }
    return 0;
}
#else
int SocketSetKeepAlive(int fd)
{
    int ret, error, flag, alive, idle, cnt, intv;
    /* Set: use keepalive on fd */
    alive = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &alive, sizeof(alive)) != 0) {
        DebugPrint("Set keep alive");
        return -1;
    }

    idle = 10;
    if (setsockopt(fd, SOL_TCP, TCP_KEEPIDLE, &idle, sizeof(idle)) != 0) {
        DebugPrint("Set keepalive idle error: %s.\n", strerror(errno));
        return -1;
    }

    intv = 5;
    if (setsockopt(fd, SOL_TCP, TCP_KEEPINTVL, &intv, sizeof intv) != 0) {
        DebugPrint("Set keepalive intv :");
        return -1;
    }

    cnt = 3;
    if (setsockopt(fd, SOL_TCP, TCP_KEEPCNT, &cnt, sizeof cnt) != 0) {
        DebugPrint("Set keepalive cnt :");
        return -1;
    }

    return 0;
}
#endif

PRIVATE int createIcmpSocket(char *pSrcAddr, unsigned short port)
{
    int uSock = INVALID_SOCKET;
    struct sockaddr_in srcAddr;
    unsigned long bindaddr = INADDR_NONE;

#ifdef WIN32
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif
    memset(&srcAddr, 0, sizeof(srcAddr));
    srcAddr.sin_family = AF_INET;
    srcAddr.sin_port = htons(port);
    bindaddr = ((NULL == pSrcAddr) ? htonl(INADDR_ANY) : inet_addr(pSrcAddr));
#ifdef WIN32
    srcAddr.sin_addr.S_un.S_addr = bindaddr;
#else //defined(linux)
    srcAddr.sin_addr.s_addr = bindaddr;
#endif

    if ((uSock = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP)) <= 0) {
        perror("create icmp socket");
        uSock = INVALID_SOCKET;
    }
    if (bind(uSock, (struct sockaddr *) &srcAddr, sizeof(srcAddr)) < 0) {
        closesocket(uSock);
        uSock = INVALID_SOCKET;
        perror("udp bind error");
    }
    return uSock;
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
#if 0
    pIcmpHdr->id = (unsigned short)GetCurrentProcessId();
#else
    pIcmpHdr->id = (unsigned short) getpid();
#endif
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
    int ret = 0;
    int sRawSocket = INVALID_SOCKET;
    struct sockaddr_in dstAddr;
    struct sockaddr_in srcAddr;
    int addrLen = sizeof(struct sockaddr_in);
    int nSeq = 0;
    struct timeval beginTimeval;
    struct timeval currTimeval;
    int pingTime = 0;
    IcmpHdr_t sendIcmp;
    IcmpHdr_t *pRecvIcmp = NULL;
    unsigned char recvBuf[1536];
    int sendTimes = 0;
    int recvTimes = 0;

    if ((NULL == pRemoteAddr) || (NULL == pSendTimes) || (NULL == pRecvTimes)) {
        return -1;
    }
    *pSendTimes = 0;
    *pRecvTimes = 0;
    sRawSocket = createIcmpSocket(pLocalAddr, 0);
    if (INVALID_SOCKET == sRawSocket) {
        return -2;
    }

#ifdef WIN32
    {
        int timeOut = 1000;
        setsockopt(sRawSocket, SOL_SOCKET, SO_RCVTIMEO, (char *) &timeOut, sizeof(int));
    }
#else
    {
        struct timeval timeOut;
        timeOut.tv_sec = 1;
        timeOut.tv_usec = 0;
        setsockopt(sRawSocket, SOL_SOCKET, SO_RCVTIMEO, (void *) &timeOut, sizeof(struct timeval));
    }
#endif

    InitSocketAddr((&dstAddr), AF_INET, 0, inet_addr(pRemoteAddr));
    gettimeofday(&beginTimeval, NULL);
    do {
        initIcmpPackage(&sendIcmp, nSeq);
        nSeq++;
        ret = sendto(sRawSocket,
                     &sendIcmp,
                     sizeof(IcmpHdr_t),
                     0,
                     (struct sockaddr *) &dstAddr,
                     sizeof(struct sockaddr_in));
        if (-1 == ret) {
            DebugPrint("sendto fail: %d\r\n", GetLastError());
            goto retry;
        }
        sendTimes++;
        ret = recvfrom(sRawSocket,
                       recvBuf,
                       sizeof(recvBuf),
                       0,
                       (struct sockaddr *) &srcAddr,
                       &addrLen);
        if ((-1 == ret) || (ret < sizeof(IcmpHdr_t) + sizeof(IpHdr_t))) {
            DebugPrint("recvfrom fail: %d\r\n", GetLastError());
            goto retry;
        }

        pRecvIcmp = (IcmpHdr_t *) (recvBuf + sizeof(IpHdr_t));
        if ((pRecvIcmp->type != 0) || (pRecvIcmp->id != sendIcmp.id)) {
            DebugPrint("type[%u] id[%u][%u]\r\n", pRecvIcmp->type, pRecvIcmp->id, sendIcmp.id);
            goto retry;
        }
        recvTimes++;
        DebugPrint("%d bytes from %s,icmp_seq=%d\r\n",
                   ret,
                   inet_ntoa(srcAddr.sin_addr),
                   pRecvIcmp->seq);
        SLEEP_MSEC(900);

    retry:
        gettimeofday(&currTimeval, NULL);
        pingTime = currTimeval.tv_sec - beginTimeval.tv_sec;
    } while (pingTime <= totalTime);
    closesocket(sRawSocket);
    *pSendTimes = sendTimes;
    *pRecvTimes = recvTimes;
    return 0;
}

PUBLIC int UdpSendTo(int fd, void *pBuf, int len, int flags, char *dstIp, unsigned short port)
{
    int ret = 0;
    struct sockaddr_in dstAddr;

    InitSocketAddr((&dstAddr), AF_INET, port, inet_addr(dstIp));
    ret = sendto(fd, pBuf, len, 0, (struct sockaddr *) &dstAddr, sizeof(struct sockaddr_in));
    return ret;
}

PUBLIC int UdpSend(int fd, void *pBuf, int len, int flags)
{
    return send(fd, pBuf, len, flags);
}

PUBLIC int TcpSend(int fd, void *pBuf, int len, int flags)
{
    return send(fd, pBuf, len, flags);
}

PUBLIC int UdpRecv(int fd, void *pBuf, int bufsize, int flags)
{
    return recv(fd, pBuf, bufsize, flags);
}

PUBLIC int TcpRecv(int fd, void *pBuf, int bufsize, int flags)
{
    return recv(fd, pBuf, bufsize, flags);
}

PUBLIC int MyAccept(int fd, void *addr, int *addrlen)
{
    return accept(fd, addr, addrlen);
}

int MyCloseSocket(int fd)
{
    return closesocket(fd);
}
