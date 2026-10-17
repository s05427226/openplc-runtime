#ifndef _PLC_PAL_SOCKET_H_
#define _PLC_PAL_SOCKET_H_

#include <plc/pal/pal_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PAL sockets - platform neutral IPv4 socket API.
 *
 * Design notes
 * ------------
 *  * No native socket headers and no struct sockaddr leak into this API:
 *    winsock2.h and iec_types_all.h cannot coexist (BOOL / DATE typedefs).
 *  * Addresses are passed as a plain (addr, port) pair in network byte order
 *    so that the same code compiles for BSD sockets, Winsock and the
 *    RT-Thread SAL / lwIP stack.
 *  * Every entry point returns PAL_FAIL (-1) on error; the error code is
 *    retrieved with pal_sock_errno() and described by pal_sock_strerror().
 */

/* Invalid socket handle (all platforms). */
#define PAL_SOCKET_INVALID (-1)

/* Socket types - deliberately identical to the BSD values. */
#define PAL_SOCK_STREAM (1)
#define PAL_SOCK_DGRAM  (2)
#define PAL_SOCK_RAW    (3)

/* IPv4 address in network byte order (as returned by pal_inet_addr). */
typedef uint32_t pal_in_addr_t;

/* Platform neutral IPv4 socket address. */
typedef struct
{
    pal_in_addr_t addr; /* network byte order */
    uint16_t      port; /* network byte order */
} pal_sockaddr_t;

/* Initialise the socket stack. Must be called once before any other PAL
 * socket call (WSAStartup on Windows, a no-op elsewhere). */
int pal_sock_init(void);

/* Release the socket stack (WSACleanup on Windows). */
void pal_sock_cleanup(void);

/* Create a socket of the given type. Returns fd or PAL_SOCKET_INVALID. */
int pal_sock_open(int type);

/* Listen for incoming connections (stream sockets). */
int pal_sock_listen(int fd, int backlog);

/* Close a socket. Returns PAL_OK / PAL_FAIL. */
int pal_sock_close(int fd);

/* Bind to a local address/port. */
int pal_sock_bind(int fd, const pal_sockaddr_t *addr);

/* Connect a stream socket. */
int pal_sock_connect(int fd, const pal_sockaddr_t *addr);

/* Accept an incoming connection; peer address (optional) in *peer. */
int pal_sock_accept(int fd, pal_sockaddr_t *peer);

/* Stream / datagram send. Returns the number of bytes sent. */
int pal_sock_send(int fd, const void *buf, uint32_t len);
int pal_sock_sendto(int fd, const void *buf, uint32_t len, const pal_sockaddr_t *to);

/* Stream / datagram receive. Returns the number of bytes received. */
int pal_sock_recv(int fd, void *buf, uint32_t len);
int pal_sock_recvfrom(int fd, void *buf, uint32_t len, pal_sockaddr_t *from);

/* Generic integer setsockopt(). */
int pal_sock_setsockopt_int(int fd, int level, int option, int value);

/* Receive / send timeout in milliseconds. */
int pal_sock_set_rcvtimeo_ms(int fd, uint32_t ms);
int pal_sock_set_sndtimeo_ms(int fd, uint32_t ms);

/* Bind a socket to a network interface by name ("eth0").
 * No-op (PAL_OK) where the OS does not support it. */
int pal_sock_bind_device(int fd, const char *ifname);

/* Enable TCP keep-alive with sane platform defaults. */
int pal_sock_set_keepalive(int fd);

/* Multicast: join a group, optionally on a specific local interface. */
int pal_sock_join_multicast(int fd, const char *src_addr, const char *mcast_addr);

/* Set the outgoing multicast interface and TTL. */
int pal_sock_set_multicast_if(int fd, pal_in_addr_t iface);
int pal_sock_set_multicast_ttl(int fd, uint8_t ttl);

/* Allow broadcast on a datagram socket. */
int pal_sock_set_broadcast(int fd);

/* Disable the Nagle algorithm on a stream socket. */
int pal_sock_set_nodelay(int fd);

/* Increase the send/receive buffer size. */
int pal_sock_set_sndbuf(int fd, int size);
int pal_sock_set_rcvbuf(int fd, int size);

/* Allow immediate reuse of a local address. */
int pal_sock_set_reuseaddr(int fd);

/* Error reporting. */
int         pal_sock_errno(void);
const char *pal_sock_strerror(int err);

/* IPv4 text <-> binary conversion. */
pal_in_addr_t pal_inet_addr(const char *cp);
void          pal_inet_ntoa(pal_in_addr_t addr, char *out, uint32_t outsz);

/* Host / network byte order conversion for 16 bit values. */
uint16_t pal_htons(uint16_t hostshort);
uint16_t pal_ntohs(uint16_t netshort);

#ifdef __cplusplus
}
#endif

#endif /* _PLC_PAL_SOCKET_H_ */
