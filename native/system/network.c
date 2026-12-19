// OpenOrbis implementation of the .NET Unix networking PAL. Address
// serialization is also usable for families without a native transport.
#include <orbis/libkernel.h>
#include <strings.h>
#include <netinet/in.h>
#include <sys/un.h>
#include "pal_networking.h"
#include "pal_interfaceaddresses.h"
#include "pal_networkchange.h"

enum {
    FamilyOffset = offsetof(struct sockaddr, sa_family),
    PortOffset = offsetof(struct sockaddr_in, sin_port),
    InetSize = sizeof(struct sockaddr_in),
    Inet6Size = sizeof(struct sockaddr_in6),
    V6Bytes = sizeof(struct in6_addr)
};
_Static_assert(offsetof(struct sockaddr_in, sin_family) == FamilyOffset &&
               offsetof(struct sockaddr_in6, sin6_family) == FamilyOffset &&
               offsetof(struct sockaddr_in6, sin6_port) == PortOffset &&
               V6Bytes == 16 && InetSize == 16 && Inet6Size == 28, "Orbis address ABI");

int32_t SystemNative_GetSocketAddressSizes(int32_t *inet, int32_t *inet6, int32_t *uds, int32_t *max)
{
    if (!inet || !inet6 || !uds || !max) return Error_EFAULT;
    *inet = InetSize;
    *inet6 = Inet6Size;
    *uds = sizeof(struct sockaddr_un);
    *max = sizeof(struct sockaddr_storage);
    return Error_SUCCESS;
}

int32_t SystemNative_GetMaximumAddressSize(void) { return sizeof(struct sockaddr_storage); }

void SystemNative_GetDomainSocketSizes(int32_t *offset, int32_t *size, int32_t *addressSize)
{
    *offset = offsetof(struct sockaddr_un, sun_path);
    *size = sizeof(((struct sockaddr_un *)0)->sun_path);
    *addressSize = sizeof(struct sockaddr_un);
}

int32_t SystemNative_GetAddressFamily(const uint8_t *address, int32_t length, int32_t *family)
{
    if (!address || length <= FamilyOffset || !family) return Error_EFAULT;
    switch (address[FamilyOffset]) {
    case AF_UNSPEC: *family = AddressFamily_AF_UNSPEC; break;
    case AF_INET: *family = AddressFamily_AF_INET; break;
    case AF_INET6: *family = AddressFamily_AF_INET6; break;
    case AF_UNIX: *family = AddressFamily_AF_UNIX; break;
    case AF_LINK: *family = AddressFamily_AF_LINK; break;
    default: *family = AddressFamily_AF_UNKNOWN; break;
    }
    return Error_SUCCESS;
}

int32_t SystemNative_SetAddressFamily(uint8_t *address, int32_t length, int32_t family)
{
    if (!address || length <= FamilyOffset) return Error_EFAULT;
    switch (family) {
    case AddressFamily_AF_UNSPEC: address[FamilyOffset] = AF_UNSPEC; break;
    case AddressFamily_AF_INET: address[FamilyOffset] = AF_INET; break;
    case AddressFamily_AF_INET6: address[FamilyOffset] = AF_INET6; break;
    case AddressFamily_AF_UNIX: address[FamilyOffset] = AF_UNIX; break;
    case AddressFamily_AF_LINK: address[FamilyOffset] = AF_LINK; break;
    default: return Error_EAFNOSUPPORT;
    }
    return Error_SUCCESS;
}

static int port_error(const uint8_t *address, int32_t length)
{
    if (!address || length <= FamilyOffset) return Error_EFAULT;
    switch (address[FamilyOffset]) {
    case AF_INET: return length < InetSize ? Error_EFAULT : Error_SUCCESS;
    case AF_INET6: return length < Inet6Size ? Error_EFAULT : Error_SUCCESS;
    default: return Error_EAFNOSUPPORT;
    }
}

int32_t SystemNative_GetPort(const uint8_t *address, int32_t length, uint16_t *port)
{
    if (!port) return Error_EFAULT;
    int error = port_error(address, length);
    if (error) return error;
    *port = (uint16_t)((address[PortOffset] << 8) | address[PortOffset + 1]);
    return Error_SUCCESS;
}

int32_t SystemNative_SetPort(uint8_t *address, int32_t length, uint16_t port)
{
    int error = port_error(address, length);
    if (error) return error;
    address[PortOffset] = (uint8_t)(port >> 8);
    address[PortOffset + 1] = (uint8_t)port;
    return Error_SUCCESS;
}

int32_t SystemNative_GetIPv4Address(const uint8_t *address, int32_t length, uint32_t *ip)
{
    if (!address || !ip || length < InetSize) return Error_EFAULT;
    if (address[FamilyOffset] != AF_INET) return Error_EINVAL;
    memcpy(ip, address + offsetof(struct sockaddr_in, sin_addr), sizeof(*ip));
    return Error_SUCCESS;
}

int32_t SystemNative_SetIPv4Address(uint8_t *address, int32_t length, uint32_t ip)
{
    if (!address || length < InetSize) return Error_EFAULT;
    if (address[FamilyOffset] != AF_INET) return Error_EINVAL;
    memcpy(address + offsetof(struct sockaddr_in, sin_addr), &ip, sizeof(ip));
    return Error_SUCCESS;
}

int32_t SystemNative_GetIPv6Address(const uint8_t *address, int32_t length, uint8_t *ip,
                                    int32_t ipLength, uint32_t *scope)
{
    if (!address || !ip || !scope || length < Inet6Size || ipLength < V6Bytes) return Error_EFAULT;
    if (address[FamilyOffset] != AF_INET6) return Error_EINVAL;
    memcpy(ip, address + offsetof(struct sockaddr_in6, sin6_addr), V6Bytes);
    memcpy(scope, address + offsetof(struct sockaddr_in6, sin6_scope_id), sizeof(*scope));
    return Error_SUCCESS;
}

int32_t SystemNative_SetIPv6Address(uint8_t *address, int32_t length, uint8_t *ip,
                                    int32_t ipLength, uint32_t scope)
{
    if (!address || !ip || length < Inet6Size || ipLength < V6Bytes) return Error_EFAULT;
    if (address[FamilyOffset] != AF_INET6) return Error_EINVAL;
    memset(address + offsetof(struct sockaddr_in6, sin6_flowinfo), 0, sizeof(uint32_t));
    memcpy(address + offsetof(struct sockaddr_in6, sin6_addr), ip, V6Bytes);
    memcpy(address + offsetof(struct sockaddr_in6, sin6_scope_id), &scope, sizeof(scope));
    return Error_SUCCESS;
}

// SceNet and libkernel have separate descriptor namespaces. Never send an
// untagged file handle to SceNet, including an arbitrary handle from user code.
#include "orbis_net.h"
#include "socket_io.h"

static int net_error(int rc)
{
    if (rc >= 0) return Error_SUCCESS;
    int e = (uint32_t)rc >> 8 == 0x804101 ? rc & 255 : *net_errno_loc();
    errno = e > 0 ? e : EIO;
    return SystemNative_ConvertErrorPlatformToPal(errno);
}

// SceNet epoll is level-triggered. SocketAsyncEngine requests both directions
// once and expects an edge on readiness. Deliver each direction once, then
// rearm on EAGAIN. Leaving EPOLLOUT enabled spins an idle connected socket.
typedef struct ManagedSocket {
    struct ManagedSocket *next;
    int id, type, listening;
    int port, wanted, armed;
    uint64_t generation;
    uintptr_t data;
} ManagedSocket;

static atomic_flag socket_lock = ATOMIC_FLAG_INIT;
static ManagedSocket *sockets;
static uint64_t next_id;
static int initialized;

static void acquire(void)
{
    while (atomic_flag_test_and_set_explicit(&socket_lock, memory_order_acquire))
        sceKernelUsleep(10);
}

static void release(void)
{
    atomic_flag_clear_explicit(&socket_lock, memory_order_release);
}

static int ensure_net(void)
{
    acquire();
    int rc = initialized ? 0 : sceNetInit();
    if (!rc) initialized = 1;
    release();
    return net_error(rc);
}

static ManagedSocket *find_socket(int id)
{
    for (ManagedSocket *s = sockets; s; s = s->next)
        if (s->id == id) return s;
    return NULL;
}

static int arm(ManagedSocket *s, int flags)
{
    if (flags == s->armed) return 0;
    int op = !flags ? NetDel : !s->armed ? NetAdd : NetMod;
    NetEvent event = { .events = flags, .data = s->generation };
    int rc = net_epoll_control(s->port, op, s->id, flags ? &event : NULL);
    if (rc < 0) return net_error(rc);
    s->armed = flags;
    return 0;
}

static int rearm(int id, int flags)
{
    acquire();
    ManagedSocket *s = find_socket(id);
    int error = !s ? Error_EBADF : arm(s, s->armed | (flags & s->wanted));
    release();
    return error;
}

static int io_error(int id, int rc, int direction)
{
    int error = net_error(rc);
    if (error == Error_EAGAIN || error == Error_EINPROGRESS) {
        int change = rearm(id, direction);
        if (change) return change;
    }
    return error;
}

static int close_socket(intptr_t fd)
{
    int id = (int)fd - SocketTag;
    acquire();
    ManagedSocket **p = &sockets;
    while (*p && (*p)->id != id) p = &(*p)->next;
    ManagedSocket *s = *p;
    if (s) {
        *p = s->next;
        // Closing the native socket also drops all epoll registrations.
        if (s->armed) arm(s, 0);
    }
    release();
    if (!s) { errno = EBADF; return -1; }
    free(s);
    return net_error(sceNetSocketClose(id)) ? -1 : 0;
}

static int socket_blocking(intptr_t fd, int *value, int set)
{
    if (!value) { errno = EFAULT; return -1; }
    unsigned size = sizeof(*value);
    int id = (int)fd - SocketTag;
    int rc = set ? sceNetSetsockopt(id, NetSocket, NetNonBlocking, value, size)
                 : sceNetGetsockopt(id, NetSocket, NetNonBlocking, value, &size);
    return net_error(rc) ? -1 : 0;
}

static int poll_sockets(PollEvent *events, uint32_t count, int32_t milliseconds, uint32_t *triggered);
static const OrbisSocketOps socket_ops = {close_socket, socket_blocking, poll_sockets};

static int track(int id, int type, intptr_t *fd)
{
    if (id < 0) return net_error(id);
    ManagedSocket *s = id < SocketTag ? calloc(1, sizeof(*s)) : NULL;
    if (!s) {
        sceNetSocketClose(id);
        return id >= SocketTag ? Error_EMFILE : Error_ENOMEM;
    }
    s->id = id;
    s->type = type;
    s->port = -1;
    acquire();
    s->generation = ++next_id;
    s->next = sockets;
    sockets = s;
    release();
    atomic_store(&orbis_socket_ops, &socket_ops);
    *fd = SocketTag + id;
    return Error_SUCCESS;
}

int32_t SystemNative_Socket(int32_t family, int32_t type, int32_t protocol, intptr_t *fd)
{
    if (!fd) return Error_EFAULT;
    *fd = -1;
    if (family != AddressFamily_AF_INET) {
        errno = EAFNOSUPPORT;
        return Error_EAFNOSUPPORT;
    }
    if ((type != SocketType_SOCK_STREAM && type != SocketType_SOCK_DGRAM) ||
        (protocol && protocol != (type == SocketType_SOCK_STREAM ? ProtocolType_PT_TCP : ProtocolType_PT_UDP)))
        return Error_EPROTONOSUPPORT;
    int error = ensure_net();
    if (error) return error;
    return track(sceNetSocket("dotnet", ORBIS_NET_AF_INET, type, protocol), type, fd);
}

int32_t SystemNative_PlatformSupportsDualModeIPv4PacketInfo(void) { return 0; }

int32_t SystemNative_CreateSocketEventPort(intptr_t *port)
{
    if (!port) return Error_EFAULT;
    *port = -1;
    int error = ensure_net();
    if (error) return error;
    int id = net_epoll_create("dotnet-async", 0);
    if (id < 0) return net_error(id);
    *port = id;
    return 0;
}

int32_t SystemNative_CloseSocketEventPort(intptr_t port)
{
    acquire();
    int rc = net_epoll_destroy((int)port);
    if (!rc) for (ManagedSocket *s = sockets; s; s = s->next)
        if (s->port == port) { s->wanted = s->armed = 0; s->port = -1; }
    release();
    return net_error(rc);
}

int32_t SystemNative_TryChangeSocketEventRegistration(intptr_t port, intptr_t fd, int32_t current,
                                                      int32_t next, uintptr_t data)
{
    if (!is_socket_id(fd)) return Error_EBADF;
    if ((current | next) & ~(SocketEvents_SA_READ | SocketEvents_SA_WRITE)) return Error_ENOTSUP;
    acquire();
    ManagedSocket *s = find_socket((int)fd - SocketTag);
    int error;
    if (!s) error = Error_EBADF;
    else if (s->wanted != current || (current && s->port != port)) error = Error_EINVAL;
    else {
        s->port = (int)port;
        error = arm(s, next);
        if (!error) { s->wanted = next; s->data = data; }
    }
    release();
    return error;
}

int32_t SystemNative_WaitForSocketEvents(intptr_t port, SocketEvent *buffer, int32_t *count)
{
    if (!buffer || !count) return Error_EFAULT;
    if (*count <= 0) return Error_EINVAL;
    enum { Batch = 64 };
    NetEvent events[Batch];
    int capacity = *count < Batch ? *count : Batch;
    *count = 0;
    while (!*count) {
        int n = net_epoll_wait((int)port, events, capacity, -1);
        if (n < 0) {
            int error = net_error(n);
            if (error == Error_EINTR) continue;
            return error;
        }
        acquire();
        for (int i = 0; i < n; ++i) {
            ManagedSocket *s = find_socket((int)events[i].ident);
            if (!s || s->port != port || events[i].data != s->generation) continue;
            int flags = events[i].events;
            int mask = flags & s->armed;
            if (flags & (NetErr | NetHup)) mask |= s->armed;
            if (!mask) continue;
            int err = arm(s, s->armed & ~mask);
            if (err) { release(); return err; }
            if (flags & NetErr) mask |= SocketEvents_SA_ERROR;
            if (flags & NetHup) mask |= SocketEvents_SA_READCLOSE;
            buffer[(*count)++] = (SocketEvent){ .Data = s->data, .Events = mask };
        }
        release();
    }
    return 0;
}

// Poll is also used to confirm a non-blocking connect. A separate port keeps
// synchronous waits independent of the async engine's one-shot notifications.
static int poll_sockets(PollEvent *events, uint32_t count, int32_t milliseconds, uint32_t *triggered)
{
    if (milliseconds < -1 || count > INT32_MAX) return Error_EINVAL;
    int port = net_epoll_create("dotnet-poll", 0);
    if (port < 0) return net_error(port);
    int error = 0;
    NetEvent *ready = calloc(count, sizeof(*ready));
    if (!ready) { net_epoll_destroy(port); return Error_ENOMEM; }
    int registered = 0;
    for (uint32_t i = 0; i < count; i++) {
        int fd = events[i].FileDescriptor;
        if (!is_socket_id(fd)) continue;
        uint32_t j = 0;
        while (j < i && events[j].FileDescriptor != fd) j++;
        if (j < i) continue;
        int flags = 0;
        for (j = i; j < count; ++j) if (events[j].FileDescriptor == fd) flags |= events[j].Events;
        NetEvent ev = { .events = (flags & PAL_POLLIN ? NetIn : 0) | (flags & PAL_POLLOUT ? NetOut : 0),
                        .data = (uint32_t)fd };
        if (!ev.events) { error = Error_ENOTSUP; goto done; }
        int rc = net_epoll_control(port, NetAdd, fd - SocketTag, &ev);
        if (rc < 0) { error = net_error(rc); goto done; }
        ++registered;
    }
    if (registered) {
        int64_t timeout = (int64_t)milliseconds * 1000;
        int n;
        do {
            int us = timeout < 0 ? -1 : timeout > INT32_MAX ? INT32_MAX : (int)timeout;
            n = net_epoll_wait(port, ready, registered, us);
            if (n < 0) { error = net_error(n); goto done; }
            if (timeout > 0) timeout -= us;
        } while (!n && timeout > 0);
        for (int i = 0; i < n; ++i) {
            int mask = ready[i].events;
            for (uint32_t j = 0; j < count; ++j) {
                PollEvent *e = &events[j];
                if (e->FileDescriptor != (int)ready[i].data) continue;
                int flags = (mask & NetIn ? PAL_POLLIN : 0) | (mask & NetOut ? PAL_POLLOUT : 0);
                e->TriggeredEvents = (flags & e->Events) | (mask & NetErr ? PAL_POLLERR : 0)
                                   | (mask & NetHup ? PAL_POLLHUP : 0);
                if (e->TriggeredEvents) ++*triggered;
            }
        }
    }
done:
    free(ready);
    net_epoll_destroy(port);
    return error;
}

static int make_address(OrbisNetSockaddr *out, const uint8_t *address, int32_t length)
{
    if (!address || length < InetSize) return Error_EFAULT;
    if (address[FamilyOffset] != ORBIS_NET_AF_INET) return Error_EAFNOSUPPORT;
    memcpy(out, address, sizeof(*out));
    out->len = InetSize;
    return 0;
}

int32_t SystemNative_Bind(intptr_t fd, int32_t protocol, uint8_t *address, int32_t length)
{
    (void)protocol;
    if (!is_socket_id(fd)) return Error_EBADF;
    OrbisNetSockaddr local;
    int err = make_address(&local, address, length);
    return err ? err : net_error(sceNetBind((int)fd - SocketTag, &local, sizeof(local)));
}

int32_t SystemNative_Listen(intptr_t fd, int32_t backlog)
{
    if (!is_socket_id(fd)) return Error_EBADF;
    int id = (int)fd - SocketTag;
    int error = net_error(sceNetListen(id, backlog));
    if (!error) {
        acquire();
        ManagedSocket *s = find_socket(id);
        if (s) s->listening = 1;
        release();
    }
    return error;
}

int32_t SystemNative_Accept(intptr_t fd, uint8_t *address, int32_t *length, intptr_t *accepted)
{
    if (!accepted || !length || !address || *length < InetSize) return Error_EFAULT;
    *accepted = -1;
    if (!is_socket_id(fd)) return Error_EBADF;
    int id = (int)fd - SocketTag;
    OrbisNetSockaddr peer;
    unsigned size = sizeof(peer);
    int rc = sceNetAccept(id, &peer, &size);
    if (rc < 0) return io_error(id, rc, NetIn);
    memcpy(address, &peer, sizeof(peer));
    *length = (int32_t)size;
    return track(rc, SocketType_SOCK_STREAM, accepted);
}

int32_t SystemNative_Connect(intptr_t fd, uint8_t *address, int32_t length)
{
    if (!is_socket_id(fd)) return Error_EBADF;
    OrbisNetSockaddr remote;
    int err = make_address(&remote, address, length);
    if (err) return err;
    int id = (int)fd - SocketTag;
    return io_error(id, sceNetConnect(id, &remote, sizeof(remote)), NetOut);
}

int32_t SystemNative_Shutdown(intptr_t fd, int32_t mode)
{
    if (!is_socket_id(fd)) return Error_EBADF;
    if (mode < 0 || mode > 2) return Error_EINVAL;
    return net_error(sceNetShutdown((int)fd - SocketTag, mode));
}

static int socket_name(intptr_t fd, uint8_t *address, int32_t *length, int peer)
{
    if (!is_socket_id(fd)) return Error_EBADF;
    if (!address || !length || *length < InetSize) return Error_EFAULT;
    OrbisNetSockaddr result;
    unsigned size = sizeof(result);
    int id = (int)fd - SocketTag;
    int rc = peer ? sceNetGetpeername(id, &result, &size) : sceNetGetsockname(id, &result, &size);
    if (rc < 0) return net_error(rc);
    memcpy(address, &result, sizeof(result));
    *length = (int)size;
    return 0;
}

int32_t SystemNative_GetPeerName(intptr_t fd, uint8_t *address, int32_t *length)
{
    return socket_name(fd, address, length, 1);
}

int32_t SystemNative_GetSockName(intptr_t fd, uint8_t *address, int32_t *length)
{
    return socket_name(fd, address, length, 0);
}

int32_t SystemNative_GetSocketType(intptr_t fd, int32_t *family, int32_t *type, int32_t *protocol, int32_t *listening)
{
    if (!family || !type || !protocol || !listening) return Error_EFAULT;
    if (!is_socket_id(fd)) return Error_ENOTSOCK;
    acquire();
    ManagedSocket *s = find_socket((int)fd - SocketTag);
    if (!s) { release(); return Error_EBADF; }
    *family = AddressFamily_AF_INET;
    *type = s->type;
    *protocol = s->type == SocketType_SOCK_STREAM ? ProtocolType_PT_TCP : ProtocolType_PT_UDP;
    *listening = s->listening;
    release();
    return 0;
}

int32_t SystemNative_GetSocketErrorOption(intptr_t fd, int32_t *error)
{
    if (!is_socket_id(fd)) return Error_EBADF;
    if (!error) return Error_EFAULT;
    int result = 0;
    unsigned size = sizeof(result);
    int rc = sceNetGetsockopt((int)fd - SocketTag, NetSocket, NetError, &result, &size);
    if (rc < 0) return net_error(rc);
    *error = SystemNative_ConvertErrorPlatformToPal(result);
    return 0;
}

int32_t SystemNative_GetRawSockOpt(intptr_t fd, int32_t level, int32_t name, uint8_t *value, int32_t *length)
{
    if (!is_socket_id(fd)) return Error_EBADF;
    if (!value || !length || *length < 0) return Error_EFAULT;
    unsigned size = (unsigned)*length;
    int rc = sceNetGetsockopt((int)fd - SocketTag, level, name, value, &size);
    if (rc < 0) return net_error(rc);
    *length = (int32_t)size;
    return 0;
}

int32_t SystemNative_SetRawSockOpt(intptr_t fd, int32_t level, int32_t name, uint8_t *value, int32_t length)
{
    if (!is_socket_id(fd)) return Error_EBADF;
    if (!value || length < 0) return Error_EFAULT;
    return net_error(sceNetSetsockopt((int)fd - SocketTag, level, name, value, (unsigned)length));
}

// Only translate .NET options with verified SceNet meaning and value layout.
static int option(int level, int name)
{
    if (level == NetSocket) {
        switch (name) {
        case SocketOptionName_SO_EXCLUSIVEADDRUSE: return SocketOptionName_SO_REUSEADDR;
        case SocketOptionName_SO_REUSEADDR: case SocketOptionName_SO_KEEPALIVE:
        case SocketOptionName_SO_BROADCAST: case SocketOptionName_SO_ERROR:
        case SocketOptionName_SO_SNDBUF: case SocketOptionName_SO_RCVBUF:
        case SocketOptionName_SO_TYPE: return name;
        }
    } else if (level == SocketOptionLevel_SOL_TCP && name == SocketOptionName_SO_TCP_NODELAY) {
        return name;
    } else if (level == SocketOptionLevel_SOL_IP) {
        switch (name) {
        case SocketOptionName_SO_IP_TTL: case SocketOptionName_SO_IP_TOS:
        case SocketOptionName_SO_IP_MULTICAST_TTL: case SocketOptionName_SO_IP_MULTICAST_LOOP:
            return name;
        case SocketOptionName_SO_IP_DONTFRAGMENT: return 67;
        }
    }
    return -1;
}

int32_t SystemNative_GetSockOpt(intptr_t fd, int32_t level, int32_t name, uint8_t *value, int32_t *length)
{
    int native = option(level, name);
    if (native < 0) return Error_ENOPROTOOPT;
    if (!length || !value || *length < 4) return Error_EFAULT;
    int rc = SystemNative_GetRawSockOpt(fd, level, native, value, length);
    if (!rc && level == NetSocket && name == SocketOptionName_SO_EXCLUSIVEADDRUSE) {
        int v;
        memcpy(&v, value, 4);
        v = !v;
        memcpy(value, &v, 4);
    }
    return rc;
}

int32_t SystemNative_SetSockOpt(intptr_t fd, int32_t level, int32_t name, uint8_t *value, int32_t length)
{
    int native = option(level, name);
    if (native < 0) return Error_ENOPROTOOPT;
    if (length != 4 || !value) return Error_EINVAL;
    int v;
    memcpy(&v, value, 4);
    if (level == NetSocket && name == SocketOptionName_SO_EXCLUSIVEADDRUSE) v = !v;
    return SystemNative_SetRawSockOpt(fd, level, native, (uint8_t *)&v, sizeof(v));
}

int32_t SystemNative_GetLingerOption(intptr_t fd, LingerOption *linger)
{
    int size = sizeof(*linger);
    _Static_assert(sizeof(LingerOption) == sizeof(OrbisNetLinger), "linger ABI");
    return SystemNative_GetRawSockOpt(fd, NetSocket, 0x80, (uint8_t *)linger, &size);
}

int32_t SystemNative_SetLingerOption(intptr_t fd, LingerOption *linger)
{
    return SystemNative_SetRawSockOpt(fd, NetSocket, 0x80, (uint8_t *)linger, sizeof(*linger));
}

static int set_timeout(intptr_t fd, int option, int ms)
{
    if (ms < 0 || ms > INT32_MAX / 1000) return Error_EINVAL;
    int us = ms * 1000;
    return SystemNative_SetRawSockOpt(fd, NetSocket, option, (uint8_t *)&us, sizeof(us));
}

int32_t SystemNative_SetReceiveTimeout(intptr_t fd, int32_t ms) { return set_timeout(fd, NetRecvTimeout, ms); }
int32_t SystemNative_SetSendTimeout(intptr_t fd, int32_t ms) { return set_timeout(fd, NetSendTimeout, ms); }

int32_t SystemNative_GetBytesAvailable(intptr_t fd, int32_t *available)
{
    if (!is_socket_id(fd)) return Error_EBADF;
    if (!available) return Error_EFAULT;
    // SceNet MSG_PEEKLEN | MSG_DONTWAIT. Never consume data for Available.
    int rc = sceNetRecv((int)fd - SocketTag, NULL, INT32_MAX, 0x400082);
    *available = rc < 0 ? 0 : rc;
    int err = net_error(rc);
    return err == Error_EAGAIN ? 0 : err;
}

static int translate_flags(int flags)
{
    if (flags & ~(SocketFlags_MSG_PEEK | SocketFlags_MSG_DONTWAIT)) return -1;
    return (flags & SocketFlags_MSG_PEEK) | (flags & SocketFlags_MSG_DONTWAIT ? 0x80 : 0);
}

static int transfer(intptr_t fd, void *buffer, int length, int flags, int *bytes, int send)
{
    if (!is_socket_id(fd)) return Error_EBADF;
    if (!bytes || (!buffer && length)) return Error_EFAULT;
    *bytes = 0;
    int native = translate_flags(flags);
    if (length < 0 || native < 0 || (send && (native & SocketFlags_MSG_PEEK))) return Error_EINVAL;
    int id = (int)fd - SocketTag;
    int rc = send ? sceNetSend(id, buffer, (size_t)length, native)
                  : sceNetRecv(id, buffer, (size_t)length, native);
    if (rc < 0) return io_error(id, rc, send ? NetOut : NetIn);
    *bytes = rc;
    return 0;
}

int32_t SystemNative_Receive(intptr_t fd, void *buffer, int32_t length, int32_t flags, int32_t *bytes)
{
    return transfer(fd, buffer, length, flags, bytes, 0);
}

int32_t SystemNative_Send(intptr_t fd, void *buffer, int32_t length, int32_t flags, int32_t *bytes)
{
    return transfer(fd, buffer, length, flags, bytes, 1);
}

static int transfer_message(intptr_t fd, MessageHeader *m, int flags, int64_t *bytes, int send)
{
    if (!is_socket_id(fd)) return Error_EBADF;
    if (!bytes || !m || !m->IOVectors) return Error_EFAULT;
    *bytes = 0;
    int native = translate_flags(flags);
    if (native < 0 || m->IOVectorCount <= 0 || (send && (native & SocketFlags_MSG_PEEK))) return Error_EINVAL;
    if (m->ControlBufferLen) return Error_ENOTSUP;
    _Static_assert(sizeof(IOVector) == sizeof(OrbisNetIovec) &&
                   offsetof(IOVector, Count) == offsetof(OrbisNetIovec, iov_len), "iovec layout");
    OrbisNetSockaddr address;
    OrbisNetMsghdr header = {
        .msg_iov = (OrbisNetIovec *)m->IOVectors,
        .msg_iovlen = m->IOVectorCount
    };
    if (m->SocketAddress && m->SocketAddressLen) {
        if (m->SocketAddressLen < InetSize) return Error_EFAULT;
        if (send) {
            int rc = make_address(&address, m->SocketAddress, m->SocketAddressLen);
            if (rc) return rc;
        }
        header.msg_name = &address;
        header.msg_namelen = sizeof(address);
    }
    int id = (int)fd - SocketTag;
    int rc = send ? sceNetSendmsg(id, &header, native) : sceNetRecvmsg(id, &header, native);
    if (rc < 0) return io_error(id, rc, send ? NetOut : NetIn);
    if (!send) {
        m->SocketAddressLen = (int)header.msg_namelen;
        if (header.msg_name && header.msg_namelen == sizeof(address))
            memcpy(m->SocketAddress, &address, sizeof(address));
        m->Flags = 0;
    }
    *bytes = rc;
    return 0;
}

int32_t SystemNative_ReceiveMessage(intptr_t fd, MessageHeader *message, int32_t flags, int64_t *bytes)
{
    return transfer_message(fd, message, flags, bytes, 0);
}

int32_t SystemNative_SendMessage(intptr_t fd, MessageHeader *message, int32_t flags, int64_t *bytes)
{
    return transfer_message(fd, message, flags, bytes, 1);
}

int32_t SystemNative_GetHostEntryForName(const uint8_t *address, int32_t family, HostEntry *entry)
{
    if (!address || !entry) return GetAddrInfoErrorFlags_EAI_BADARG;
    *entry = (HostEntry){0};
    if (family != AddressFamily_AF_UNSPEC && family != AddressFamily_AF_INET)
        return GetAddrInfoErrorFlags_EAI_FAMILY;
    const char *name = (const char *)address;
    size_t len = strlen(name);
    if (!len || len > 254) return GetAddrInfoErrorFlags_EAI_NONAME;
    // The emulator special-cases the first nine bytes. Do not silently turn
    // a different hostname beginning with "localhost" into a loopback peer.
    if (!strncasecmp(name, "localhost", 9)) {
        if (len != 9 && (len != 10 || name[9] != '.')) return GetAddrInfoErrorFlags_EAI_NONAME;
        name = "localhost";
    }
    if (ensure_net()) return GetAddrInfoErrorFlags_EAI_SYSTEM;
    int pool = sceNetPoolCreate("dotnet-dns", 16 * 1024, 0);
    if (pool < 0) { net_error(pool); return GetAddrInfoErrorFlags_EAI_SYSTEM; }
    int resolver = sceNetResolverCreate("dotnet", pool, 0);
    OrbisNetInAddr result;
    int rc = resolver < 0 ? resolver : sceNetResolverStartNtoa(resolver, name, &result, 0, 0, 0);
    if (resolver >= 0) sceNetResolverDestroy(resolver);
    sceNetPoolDestroy(pool);
    if (rc < 0) {
        switch (rc & 255) {
            case 230: case 233: case 235: return GetAddrInfoErrorFlags_EAI_NONAME;
            case 221: case 225: case 226: return GetAddrInfoErrorFlags_EAI_AGAIN;
            default: return GetAddrInfoErrorFlags_EAI_FAIL;
        }
    }
    entry->CanonicalName = (uint8_t *)strdup(name);
    entry->IPAddressList = calloc(1, sizeof(IPAddress));
    if (!entry->CanonicalName || !entry->IPAddressList) {
        SystemNative_FreeHostEntry(entry);
        return GetAddrInfoErrorFlags_EAI_MEMORY;
    }
    memcpy(entry->IPAddressList->Address, &result.s_addr, 4);
    entry->IPAddressCount = 1;
    return GetAddrInfoErrorFlags_EAI_SUCCESS;
}

void SystemNative_FreeHostEntry(HostEntry *entry)
{
    if (entry) {
        free(entry->CanonicalName);
        free(entry->IPAddressList);
        *entry = (HostEntry){0};
    }
}

int32_t SystemNative_GetNameInfo(const uint8_t *address, int32_t length, int8_t ipv6,
                                uint8_t *host, int32_t hostSize, uint8_t *service,
                                int32_t serviceSize, int32_t flags)
{
    (void)address; (void)length; (void)ipv6; (void)flags;
    if (host && hostSize > 0) *host = 0;
    if (service && serviceSize > 0) *service = 0;
    errno = ENOTSUP;
    return GetAddrInfoErrorFlags_EAI_SYSTEM;
}

uint32_t SystemNative_InterfaceNameToIndex(char *name)
{
    (void)name;
    errno = ENOTSUP;
    return 0;
}

int32_t SystemNative_GetNetworkInterfaces(int32_t *count, NetworkInterfaceInfo **interfaces,
                                         int32_t *addressCount, IpAddressInfo **addresses)
{
    if (count) *count = 0;
    if (interfaces) *interfaces = NULL;
    if (addressCount) *addressCount = 0;
    if (addresses) *addresses = NULL;
    errno = ENOTSUP;
    return -1;
}

Error SystemNative_CreateNetworkChangeListenerSocket(intptr_t *fd)
{
    if (fd) *fd = -1;
    return Error_ENOTSUP;
}

Error SystemNative_ReadEvents(intptr_t fd, NetworkChangeEvent callback)
{
    (void)fd; (void)callback;
    return Error_ENOTSUP;
}

int32_t SystemNative_CreateSocketEventBuffer(int32_t count, SocketEvent **buffer)
{
    if (!buffer || count < 0) return Error_EFAULT;
    *buffer = calloc((size_t)count, sizeof(SocketEvent));
    return *buffer ? Error_SUCCESS : Error_ENOMEM;
}

int32_t SystemNative_FreeSocketEventBuffer(SocketEvent *buffer)
{
    free(buffer);
    return Error_SUCCESS;
}

// No public equivalent is available for these platform-specific operations.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-parameter"
#define UNSUPPORTED(name, ...) \
    int32_t SystemNative_##name(__VA_ARGS__) { errno = ENOTSUP; return Error_ENOTSUP; }
UNSUPPORTED(Connectx, intptr_t fd, uint8_t *address, int32_t length, uint8_t *data, int32_t size, int32_t tfo, int *sent)
UNSUPPORTED(Disconnect, intptr_t fd)
UNSUPPORTED(GetAtOutOfBandMark, intptr_t fd, int32_t *available)
UNSUPPORTED(GetIPv4MulticastOption, intptr_t fd, int32_t name, IPv4MulticastOption *option)
UNSUPPORTED(SetIPv4MulticastOption, intptr_t fd, int32_t name, IPv4MulticastOption *option)
UNSUPPORTED(GetIPv6MulticastOption, intptr_t fd, int32_t name, IPv6MulticastOption *option)
UNSUPPORTED(SetIPv6MulticastOption, intptr_t fd, int32_t name, IPv6MulticastOption *option)
#undef UNSUPPORTED
#pragma clang diagnostic pop
