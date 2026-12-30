#include <plc/pal/pal_socket.h>

/*
 * RT-Thread backend.
 *
 * RT-Thread ships the SAL (Socket Abstraction Layer) which exposes a BSD
 * compatible socket API on top of lwIP / AT socket / WIZnet drivers. When
 * SAL is disabled this backend compiles to stubs that report "not supported"
 * so that the rest of the runtime still links.
 */

#include <rtthread.h>

#if defined(RT_USING_SAL)
#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#define PLC_RT_SAL_ACTIVE 1
#else
#define PLC_RT_SAL_ACTIVE 0
#endif

#if PLC_RT_SAL_ACTIVE

int pal_sock_init(void)
{
    return PAL_OK;
}

void pal_sock_cleanup(void)
{
}

int pal_sock_open(int type)
{
    int s = socket(AF_INET, type, 0);
    return (s < 0) ? PAL_SOCKET_INVALID : s;
}

int pal_sock_listen(int fd, int backlog)
{
    return (listen(fd, backlog) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_sock_close(int fd)
{
    return (closesocket(fd) == 0) ? PAL_OK : PAL_FAIL;
}

static void _to_native(const pal_sockaddr_t *src, struct sockaddr_in *dst)
{
    rt_memset(dst, 0, sizeof(*dst));
    dst->sin_family      = AF_INET;
    dst->sin_port        = src->port;
    dst->sin_addr.s_addr = src->addr;
}

static void _from_native(const struct sockaddr_in *src, pal_sockaddr_t *dst)
{
    if (dst == NULL)
    {
        return;
    }
    dst->addr = src->sin_addr.s_addr;
    dst->port = src->sin_port;
}

int pal_sock_bind(int fd, const pal_sockaddr_t *addr)
{
    struct sockaddr_in sa;

    _to_native(addr, &sa);
    return (bind(fd, (struct sockaddr *)&sa, sizeof(sa)) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_sock_connect(int fd, const pal_sockaddr_t *addr)
{
    struct sockaddr_in sa;

    _to_native(addr, &sa);
    return (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_sock_accept(int fd, pal_sockaddr_t *peer)
{
    struct sockaddr_in sa;
    socklen_t          len = sizeof(sa);
    int                s;

    s = accept(fd, (struct sockaddr *)&sa, &len);
    if (s < 0)
    {
        return PAL_SOCKET_INVALID;
    }
    _from_native(&sa, peer);
    return s;
}

int pal_sock_send(int fd, const void *buf, uint32_t len)
{
    return (int)send(fd, buf, (size_t)len, 0);
}

int pal_sock_sendto(int fd, const void *buf, uint32_t len, const pal_sockaddr_t *to)
{
    struct sockaddr_in sa;

    _to_native(to, &sa);
    return (int)sendto(fd, buf, (size_t)len, 0, (struct sockaddr *)&sa, sizeof(sa));
}

int pal_sock_recv(int fd, void *buf, uint32_t len)
{
    return (int)recv(fd, buf, (size_t)len, 0);
}

int pal_sock_recvfrom(int fd, void *buf, uint32_t len, pal_sockaddr_t *from)
{
    struct sockaddr_in sa;
    socklen_t          salen = sizeof(sa);
    int                n;

    n = (int)recvfrom(fd, buf, (size_t)len, 0, (struct sockaddr *)&sa, &salen);
    if (n < 0)
    {
        return n;
    }
    _from_native(&sa, from);
    return n;
}

int pal_sock_setsockopt_int(int fd, int level, int option, int value)
{
    return (setsockopt(fd, level, option, &value, sizeof(value)) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_rcvtimeo_ms(int fd, uint32_t ms)
{
    struct timeval tv;

    tv.tv_sec  = (time_t)(ms / 1000);
    tv.tv_usec = (suseconds_t)(ms % 1000) * 1000;
    return (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_sndtimeo_ms(int fd, uint32_t ms)
{
    struct timeval tv;

    tv.tv_sec  = (time_t)(ms / 1000);
    tv.tv_usec = (suseconds_t)(ms % 1000) * 1000;
    return (setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv)) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_sock_bind_device(int fd, const char *ifname)
{
    (void)fd;
    (void)ifname;
    return PAL_OK;
}

int pal_sock_set_keepalive(int fd)
{
    int alive = 1;

    return (setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &alive, sizeof(alive)) == 0)
               ? PAL_OK : PAL_FAIL;
}

int pal_sock_join_multicast(int fd, const char *src_addr, const char *mcast_addr)
{
    struct ip_mreq mreq;

    if (mcast_addr == NULL)
    {
        return PAL_FAIL;
    }
    mreq.imr_multiaddr.s_addr = inet_addr(mcast_addr);
    mreq.imr_interface.s_addr = (src_addr == NULL) ? htonl(INADDR_ANY)
                                                   : inet_addr(src_addr);
    return (setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) == 0)
               ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_multicast_if(int fd, pal_in_addr_t iface)
{
    return (setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF, &iface, sizeof(iface)) == 0)
               ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_multicast_ttl(int fd, uint8_t ttl)
{
    return (setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof(ttl)) == 0)
               ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_broadcast(int fd)
{
    int on = 1;

    return (setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on)) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_nodelay(int fd)
{
    int on = 1;

    return (setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on)) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_sndbuf(int fd, int size)
{
    return (setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &size, sizeof(size)) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_rcvbuf(int fd, int size)
{
    return (setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &size, sizeof(size)) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_reuseaddr(int fd)
{
    int on = 1;

    return (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on)) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_sock_errno(void)
{
    return errno;
}

const char *pal_sock_strerror(int err)
{
    return strerror(err);
}

pal_in_addr_t pal_inet_addr(const char *cp)
{
    return (pal_in_addr_t)inet_addr(cp);
}

uint16_t pal_htons(uint16_t hostshort)
{
    return htons(hostshort);
}

uint16_t pal_ntohs(uint16_t netshort)
{
    return ntohs(netshort);
}

void pal_inet_ntoa(pal_in_addr_t addr, char *out, uint32_t outsz)
{
    struct in_addr a;

    a.s_addr = (in_addr_t)addr;
    rt_strncpy(out, inet_ntoa(a), outsz - 1);
    out[outsz - 1] = 0;
}

#else /* !RT_USING_SAL */

int pal_sock_init(void)
{
    return PAL_FAIL;
}

void pal_sock_cleanup(void)
{
}

int pal_sock_open(int type)
{
    (void)type;
    return PAL_SOCKET_INVALID;
}

int pal_sock_listen(int fd, int backlog)
{
    (void)fd;
    (void)backlog;
    return PAL_FAIL;
}

int pal_sock_close(int fd)
{
    (void)fd;
    return PAL_FAIL;
}

int pal_sock_bind(int fd, const pal_sockaddr_t *addr)
{
    (void)fd;
    (void)addr;
    return PAL_FAIL;
}

int pal_sock_connect(int fd, const pal_sockaddr_t *addr)
{
    (void)fd;
    (void)addr;
    return PAL_FAIL;
}

int pal_sock_accept(int fd, pal_sockaddr_t *peer)
{
    (void)fd;
    (void)peer;
    return PAL_SOCKET_INVALID;
}

int pal_sock_send(int fd, const void *buf, uint32_t len)
{
    (void)fd;
    (void)buf;
    (void)len;
    return PAL_FAIL;
}

int pal_sock_sendto(int fd, const void *buf, uint32_t len, const pal_sockaddr_t *to)
{
    (void)fd;
    (void)buf;
    (void)len;
    (void)to;
    return PAL_FAIL;
}

int pal_sock_recv(int fd, void *buf, uint32_t len)
{
    (void)fd;
    (void)buf;
    (void)len;
    return PAL_FAIL;
}

int pal_sock_recvfrom(int fd, void *buf, uint32_t len, pal_sockaddr_t *from)
{
    (void)fd;
    (void)buf;
    (void)len;
    (void)from;
    return PAL_FAIL;
}

int pal_sock_setsockopt_int(int fd, int level, int option, int value)
{
    (void)fd;
    (void)level;
    (void)option;
    (void)value;
    return PAL_FAIL;
}

int pal_sock_set_rcvtimeo_ms(int fd, uint32_t ms)
{
    (void)fd;
    (void)ms;
    return PAL_FAIL;
}

int pal_sock_set_sndtimeo_ms(int fd, uint32_t ms)
{
    (void)fd;
    (void)ms;
    return PAL_FAIL;
}

int pal_sock_bind_device(int fd, const char *ifname)
{
    (void)fd;
    (void)ifname;
    return PAL_FAIL;
}

int pal_sock_set_keepalive(int fd)
{
    (void)fd;
    return PAL_FAIL;
}

int pal_sock_join_multicast(int fd, const char *src_addr, const char *mcast_addr)
{
    (void)fd;
    (void)src_addr;
    (void)mcast_addr;
    return PAL_FAIL;
}

int pal_sock_set_multicast_if(int fd, pal_in_addr_t iface)
{
    (void)fd;
    (void)iface;
    return PAL_FAIL;
}

int pal_sock_set_multicast_ttl(int fd, uint8_t ttl)
{
    (void)fd;
    (void)ttl;
    return PAL_FAIL;
}

int pal_sock_set_broadcast(int fd)
{
    (void)fd;
    return PAL_FAIL;
}

int pal_sock_set_nodelay(int fd)
{
    (void)fd;
    return PAL_FAIL;
}

int pal_sock_set_sndbuf(int fd, int size)
{
    (void)fd;
    (void)size;
    return PAL_FAIL;
}

int pal_sock_set_rcvbuf(int fd, int size)
{
    (void)fd;
    (void)size;
    return PAL_FAIL;
}

int pal_sock_set_reuseaddr(int fd)
{
    (void)fd;
    return PAL_FAIL;
}

int pal_sock_errno(void)
{
    return -1;
}

const char *pal_sock_strerror(int err)
{
    (void)err;
    return "SAL not enabled";
}

pal_in_addr_t pal_inet_addr(const char *cp)
{
    (void)cp;
    return 0;
}

void pal_inet_ntoa(pal_in_addr_t addr, char *out, uint32_t outsz)
{
    (void)addr;
    if (out != NULL && outsz > 0)
    {
        out[0] = 0;
    }
}

#endif /* RT_USING_SAL */
