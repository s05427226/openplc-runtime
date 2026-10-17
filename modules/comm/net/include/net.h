#ifndef _NET_H_
#define _NET_H_

/*
 * Network helper layer for the PLC runtime.
 *
 * This module is a thin, platform neutral wrapper around the PAL socket
 * services. It deliberately keeps the historical function names so that the
 * debug protocol code does not have to change when a platform is added.
 *
 * NO platform specific code and NO native socket headers belong here.
 */

#include <plc/pal/pal_socket.h>
#include <plc/plc_export.h>

#ifdef __cplusplus
extern "C" {
#endif

#define INVALID_SOCKET PAL_SOCKET_INVALID

/* Socket options */
PUBLIC int SetSockOptBroadcast(int fd);
PUBLIC int SetSockOptMulticast(int fd,
                               const char *pSrcAddr,
                               const char *pMultiAddr,
                               unsigned short port);

PUBLIC int SetTcpNoDelay(int fd);
PUBLIC int SetSockSendBufSize(int fd, int size);
PUBLIC int SetSockRecvBufSize(int fd, int size);
PUBLIC int SetSockSendTimeout(int fd, int timeMs);
PUBLIC int SetSockRecvTimeout(int fd, int timeMs);

/* Socket creation */
PUBLIC int CreateUdpInfSocket(char *pInfName, unsigned short port);
PUBLIC int CreateUdpSocket(char *pSrcAddr, unsigned short port);
PUBLIC int CreateBroadcastSocket(char *pSrcAddr, unsigned short port);
PUBLIC int CreateMulticaseSocket(char *pSrcAddr,
                                 const char *pMultiAddr,
                                 unsigned short port,
                                 int reuseAddr);
PUBLIC int CreateTcpSvrSocket(char *srcaddr, unsigned short port);
PUBLIC int SocketSetKeepAlive(int fd);

/* ICMP ping */
PUBLIC int Ping(char *pLocalAddr,
                char *pRemoteAddr,
                int totalTime /*seconds*/,
                int *pSendTimes,
                int *pRecvTimes);

/* Data transfer */
PUBLIC int UdpSendTo(int fd, void *pBuf, int len, int flags, char *dstIp, unsigned short port);
PUBLIC int UdpSend(int fd, void *pBuf, int len, int flags);
PUBLIC int TcpSend(int fd, void *pBuf, int len, int flags);
PUBLIC int UdpRecvFrom(int fd, void *pBuf, int bufsize, int flags, char *dstIp, unsigned short *port);
PUBLIC int UdpRecv(int fd, void *pBuf, int bufsize, int flags);
PUBLIC int TcpRecv(int fd, void *pBuf, int bufsize, int flags);

PUBLIC int MyAccept(int fd, void *addr, int *addrlen);
PUBLIC int MyCloseSocket(int fd);

#ifdef __cplusplus
}
#endif
#endif
