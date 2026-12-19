// The OpenOrbis runtime supports offline clients. Serializing IPEndPoint and
// SocketAddress is independent of opening a socket or contacting a resolver.
#include <orbis/libkernel.h>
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

// SocketProtocolSupportPal.Unix specifically checks EAFNOSUPPORT or
// EPROTONOSUPPORT. Returning ENOTSUP there would advertise online support.
int32_t SystemNative_Socket(int32_t family, int32_t type, int32_t protocol, intptr_t *fd)
{
    (void)family; (void)type; (void)protocol;
    if (!fd) return Error_EFAULT;
    *fd = -1;
    errno = EAFNOSUPPORT;
    return Error_EAFNOSUPPORT;
}

int32_t SystemNative_PlatformSupportsDualModeIPv4PacketInfo(void) { return 0; }

int32_t SystemNative_GetHostEntryForName(const uint8_t *address, int32_t family, HostEntry *entry)
{
    (void)family;
    if (!address || !entry) return GetAddrInfoErrorFlags_EAI_BADARG;
    *entry = (HostEntry){0};
    errno = ENOTSUP;
    return GetAddrInfoErrorFlags_EAI_SYSTEM;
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

// SafeSocketHandle initializes SocketAsyncEngine before the first socket()
// call, even when no address family is supported. Back its event port with
// a real kernel equeue so socket creation reaches the ordinary error path.
static int32_t queue_error(int rc)
{
    if (!rc) return Error_SUCCESS;
    int err = ((uint32_t)rc >> 16) == 0x8002 ? rc & 0xffff : EIO;
    return SystemNative_ConvertErrorPlatformToPal(err);
}

int32_t SystemNative_CreateSocketEventPort(intptr_t *port)
{
    if (!port) return Error_EFAULT;
    OrbisKernelEqueue queue = 0;
    int rc = sceKernelCreateEqueue(&queue, "dotnet-sockets");
    *port = rc ? -1 : (intptr_t)queue;
    return queue_error(rc);
}

int32_t SystemNative_CloseSocketEventPort(intptr_t port)
{
    return queue_error(sceKernelDeleteEqueue((OrbisKernelEqueue)port));
}

static int update_registration(OrbisKernelEqueue queue, int fd, int filter, int events, void *data)
{
    if (filter == SocketEvents_SA_READ)
        return events & filter ? sceKernelAddReadEvent(queue, fd, 0, data)
                               : sceKernelDeleteReadEvent(queue, fd);
    return events & filter ? sceKernelAddWriteEvent(queue, fd, 0, data)
                           : sceKernelDeleteWriteEvent(queue, fd);
}

int32_t SystemNative_TryChangeSocketEventRegistration(intptr_t port, intptr_t fd, int32_t current,
                                                      int32_t next, uintptr_t data)
{
    if (fd < 0 || fd > INT32_MAX) return Error_EBADF;
    int changed = current ^ next;
    if (changed & ~(SocketEvents_SA_READ | SocketEvents_SA_WRITE)) return Error_ENOTSUP;
    OrbisKernelEqueue q = (OrbisKernelEqueue)port;
    int rc = 0;
    if (changed & SocketEvents_SA_READ)
        rc = update_registration(q, (int)fd, SocketEvents_SA_READ, next, (void *)data);
    if (!rc && (changed & SocketEvents_SA_WRITE)) {
        rc = update_registration(q, (int)fd, SocketEvents_SA_WRITE, next, (void *)data);
        if (rc && (changed & SocketEvents_SA_READ))
            update_registration(q, (int)fd, SocketEvents_SA_READ, current, (void *)data);
    }
    return queue_error(rc);
}

int32_t SystemNative_WaitForSocketEvents(intptr_t port, SocketEvent *buffer, int32_t *count)
{
    if (!buffer || !count) return Error_EFAULT;
    if (*count <= 0) return Error_EINVAL;
    enum { BatchSize = 32 };
    OrbisKernelEvent events[BatchSize];
    int capacity = *count > BatchSize ? BatchSize : *count;
    int n = 0, rc;
    do {
        rc = sceKernelWaitEqueue((OrbisKernelEqueue)port, events, capacity, &n, NULL);
    } while ((uint32_t)rc == ORBIS_KERNEL_ERROR_EINTR);
    *count = 0;
    if (rc) return queue_error(rc);
    if (n <= 0 || n > capacity) return Error_EIO;
    for (int i = 0; i < n; ++i) {
        int mask;
        if (events[i].filter == EVFILT_READ)
            mask = SocketEvents_SA_READ | ((events[i].flags & EV_EOF) ? SocketEvents_SA_READCLOSE : 0);
        else if (events[i].filter == EVFILT_WRITE)
            mask = SocketEvents_SA_WRITE | ((events[i].flags & EV_EOF) ? SocketEvents_SA_READ : 0);
        else
            return Error_ENOTSUP;
        if (events[i].flags & EV_ERROR) mask |= SocketEvents_SA_ERROR;
        buffer[i] = (SocketEvent){ .Data = (uintptr_t)events[i].udata, .Events = mask };
    }
    *count = n;
    return Error_SUCCESS;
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

// These exact signatures remain reachable from ClientWebSocket's offline
// branch. Every transport request fails without issuing a host network call.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-parameter"
#define OFFLINE(name, ...) \
    int32_t SystemNative_##name(__VA_ARGS__) { errno = ENOTSUP; return Error_ENOTSUP; }
OFFLINE(Connect, intptr_t fd, uint8_t *address, int32_t length)
OFFLINE(Connectx, intptr_t fd, uint8_t *address, int32_t length, uint8_t *data, int32_t size, int32_t tfo, int *sent)
OFFLINE(Disconnect, intptr_t fd)
OFFLINE(Shutdown, intptr_t fd, int32_t mode)
OFFLINE(GetPeerName, intptr_t fd, uint8_t *address, int32_t *length)
OFFLINE(GetSockName, intptr_t fd, uint8_t *address, int32_t *length)
OFFLINE(GetSocketType, intptr_t fd, int32_t *family, int32_t *type, int32_t *protocol, int32_t *isListening)
OFFLINE(GetSocketErrorOption, intptr_t fd, int32_t *error)
OFFLINE(GetSockOpt, intptr_t fd, int32_t level, int32_t name, uint8_t *value, int32_t *length)
OFFLINE(SetSockOpt, intptr_t fd, int32_t level, int32_t name, uint8_t *value, int32_t length)
OFFLINE(GetIPv4MulticastOption, intptr_t fd, int32_t name, IPv4MulticastOption *option)
OFFLINE(SetIPv4MulticastOption, intptr_t fd, int32_t name, IPv4MulticastOption *option)
OFFLINE(GetIPv6MulticastOption, intptr_t fd, int32_t name, IPv6MulticastOption *option)
OFFLINE(SetIPv6MulticastOption, intptr_t fd, int32_t name, IPv6MulticastOption *option)
OFFLINE(GetLingerOption, intptr_t fd, LingerOption *option)
OFFLINE(SetLingerOption, intptr_t fd, LingerOption *option)
OFFLINE(SetReceiveTimeout, intptr_t fd, int32_t milliseconds)
OFFLINE(SetSendTimeout, intptr_t fd, int32_t milliseconds)
OFFLINE(GetBytesAvailable, intptr_t fd, int32_t *available)
OFFLINE(Receive, intptr_t fd, void *buffer, int32_t length, int32_t flags, int32_t *received)
OFFLINE(ReceiveMessage, intptr_t fd, MessageHeader *message, int32_t flags, int64_t *received)
OFFLINE(Send, intptr_t fd, void *buffer, int32_t length, int32_t flags, int32_t *sent)
OFFLINE(SendMessage, intptr_t fd, MessageHeader *message, int32_t flags, int64_t *sent)
#undef OFFLINE
#pragma clang diagnostic pop
