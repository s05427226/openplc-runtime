#ifndef _NET_H_
#define _NET_H_

/* On Windows, these headers are included in net.c to avoid
   conflicting with IEC type typedefs in iec_types_all.h. */
#ifdef _WIN32
struct in_addr;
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
#include <sys/prctl.h>
#include <pthread.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

#ifdef _WIN32
/*
	Use PUBLIC on function declarations and definitions (*.c and *.h).
	*/
#define PUBLIC __declspec(dllexport)
#define PUBLIC_DATA __declspec(dllexport)
#define PRIVATE static
#else
#define PUBLIC __attribute__((visibility("default")))
#define PUBLIC_DATA extern
#define PRIVATE static

#define closesocket(s) close(s)
#endif

#ifndef INVALID_SOCKET
#define INVALID_SOCKET (-1)
#endif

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

PUBLIC int CreateUdpInfSocket(char *pInfName, unsigned short port);
PUBLIC int CreateUdpSocket(char *pSrcAddr, unsigned short port);
PUBLIC int CreateBroadcastSocket(char *pSrcAddr, unsigned short port);
PUBLIC int CreateMulticaseSocket(char *pSrcAddr,
                                 const char *pMultiAddr,
                                 unsigned short port,
                                 int reuseAddr);
PUBLIC int CreateTcpSvrSocket(char *srcaddr, unsigned short port);
PUBLIC int SocketSetKeepAlive(int fd);
PUBLIC int Ping(char *pLocalAddr,
                char *pRemoteAddr,
                int totalTime /*seconds*/,
                int *pSendTimes,
                int *pRecvTimes);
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
