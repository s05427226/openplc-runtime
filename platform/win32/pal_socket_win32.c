#include <plc/pal/pal_socket.h>

/*
 * win32 (Winsock2) backend.
 *
 * NOTE: this translation unit is the only place in the whole project where
 * winsock2.h is included. winsock2.h pulls in windows.h, whose BOOL / DATE
 * typedefs clash with the IEC 61131-3 types used by the PLC runtime, so it
 * must never be included from any other file.
 */

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

static int _wsa_ready = 0;

int pal_sock_init(void)
{
    WSADATA wsa;

    if (_wsa_ready)
    {
        return PAL_OK;
    }
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        return PAL_FAIL;
    }
    _wsa_ready = 1;
    return PAL_OK;
}

void pal_sock_cleanup(void)
{
    if (_wsa_ready)
    {
        WSACleanup();
        _wsa_ready = 0;
    }
}

int pal_sock_open(int type)
{
    int s;

    if (pal_sock_init() != PAL_OK)
    {
        return PAL_SOCKET_INVALID;
    }

    s = (int)socket(AF_INET, type, 0);
    return (s < 0) ? PAL_SOCKET_INVALID : s;
}

int pal_sock_listen(int fd, int backlog)
{
    return (listen(fd, backlog) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_sock_close(int fd)
{
    return (closesocket((SOCKET)fd) == 0) ? PAL_OK : PAL_FAIL;
}

static void _to_native(const pal_sockaddr_t *src, struct sockaddr_in *dst)
{
    memset(dst, 0, sizeof(*dst));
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
    int                len = sizeof(sa);
    int                s;

    s = (int)accept(fd, (struct sockaddr *)&sa, &len);
    if (s < 0)
    {
        return PAL_SOCKET_INVALID;
    }
    _from_native(&sa, peer);
    return s;
}

int pal_sock_send(int fd, const void *buf, uint32_t len)
{
    return send(fd, (const char *)buf, (int)len, 0);
}

int pal_sock_sendto(int fd, const void *buf, uint32_t len, const pal_sockaddr_t *to)
{
    struct sockaddr_in sa;

    _to_native(to, &sa);
    return sendto(fd, (const char *)buf, (int)len, 0, (struct sockaddr *)&sa, sizeof(sa));
}

int pal_sock_recv(int fd, void *buf, uint32_t len)
{
    return recv(fd, (char *)buf, (int)len, 0);
}

int pal_sock_recvfrom(int fd, void *buf, uint32_t len, pal_sockaddr_t *from)
{
    struct sockaddr_in sa;
    int                salen = sizeof(sa);
    int                n;

    n = recvfrom(fd, (char *)buf, (int)len, 0, (struct sockaddr *)&sa, &salen);
    if (n < 0)
    {
        return n;
    }
    _from_native(&sa, from);
    return n;
}

int pal_sock_setsockopt_int(int fd, int level, int option, int value)
{
    return (setsockopt(fd, level, option, (const char *)&value, sizeof(value)) == 0)
               ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_rcvtimeo_ms(int fd, uint32_t ms)
{
    DWORD tv = (DWORD)ms;

    return (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv)) == 0)
               ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_sndtimeo_ms(int fd, uint32_t ms)
{
    DWORD tv = (DWORD)ms;

    return (setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tv, sizeof(tv)) == 0)
               ? PAL_OK : PAL_FAIL;
}

int pal_sock_bind_device(int fd, const char *ifname)
{
    /* SO_BINDTODEVICE is Linux only. */
    (void)fd;
    (void)ifname;
    return PAL_OK;
}

int pal_sock_set_keepalive(int fd)
{
    int alive = 1;

    if (setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, (const char *)&alive, sizeof(alive)) != 0)
    {
        return PAL_FAIL;
    }
    return PAL_OK;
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
    return (setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP,
                       (const char *)&mreq, sizeof(mreq)) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_multicast_if(int fd, pal_in_addr_t iface)
{
    return (setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF,
                       (const char *)&iface, sizeof(iface)) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_multicast_ttl(int fd, uint8_t ttl)
{
    return (setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL,
                       (const char *)&ttl, sizeof(ttl)) == 0) ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_broadcast(int fd)
{
    int on = 1;

    return (setsockopt(fd, SOL_SOCKET, SO_BROADCAST, (const char *)&on, sizeof(on)) == 0)
               ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_nodelay(int fd)
{
    int on = 1;

    return (setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char *)&on, sizeof(on)) == 0)
               ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_sndbuf(int fd, int size)
{
    return (setsockopt(fd, SOL_SOCKET, SO_SNDBUF, (const char *)&size, sizeof(size)) == 0)
               ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_rcvbuf(int fd, int size)
{
    return (setsockopt(fd, SOL_SOCKET, SO_RCVBUF, (const char *)&size, sizeof(size)) == 0)
               ? PAL_OK : PAL_FAIL;
}

int pal_sock_set_reuseaddr(int fd)
{
    int on = 1;

    return (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&on, sizeof(on)) == 0)
               ? PAL_OK : PAL_FAIL;
}

int pal_sock_errno(void)
{
    return WSAGetLastError();
}

const char *pal_sock_strerror(int err)
{
    static char buf[128];

    (void)err;
    buf[0] = 0;
    FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                   NULL, WSAGetLastError(),
                   MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                   buf, sizeof(buf) - 1, NULL);
    return buf;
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

    a.s_addr = addr;
    strncpy(out, inet_ntoa(a), outsz - 1);
    out[outsz - 1] = 0;
}
