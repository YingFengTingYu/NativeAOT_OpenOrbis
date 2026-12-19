// Guest-only coverage of the optional PAL bindings. No connection or DNS query is sent.
#include <orbis/libkernel.h>
#include "pal_dynamicload.h"
#include "pal_networking.h"
#include "pal_networkchange.h"
#include "pal_process.h"

#define CHECK(expr) do { if (!(expr)) { printf("EXTRA fail line=%d errno=%d: %s\n", __LINE__, errno, #expr); return __LINE__; } } while (0)

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    SystemNative_SysLog(PAL_LOG_DEBUG, "%s", "EXTRA syslog literal %s and %d ok");
    CHECK(!SystemNative_LoadLibrary("not-a-library") && errno == ENOTSUP);
    CHECK(strstr((const char *)SystemNative_GetLoadLibraryError(), "OpenOrbis"));
    CHECK(!SystemNative_GetProcAddress(NULL, "symbol") && errno == EINVAL);
    CHECK(!SystemNative_GetProcAddress((void *)0x42, "symbol") && errno == EBADF);
    CHECK(!SystemNative_LoadLibrary("../wrong.prx") && errno == EINVAL);
    CHECK(!SystemNative_LoadLibrary("/data/wrong.prx") && errno == EINVAL);
    CHECK(!SystemNative_LoadLibrary("/app0/missing.prx") && errno == ENOENT);
    CHECK(!SystemNative_IsMemfdSupported());
    CHECK(SystemNative_MemfdCreate("test", 0) == -1 && errno == ENOTSUP);
    CHECK(SystemNative_ShmOpen("/test", PAL_O_RDONLY, 0) == -1 && errno == ENOTSUP);
    CHECK(SystemNative_MAdvise(NULL, 1, PAL_MADV_DONTFORK) == -1 && errno == ENOTSUP);
    CHECK(SystemNative_MSync(NULL, 1, PAL_MS_SYNC) == -1 && errno == ENOTSUP);
    puts("EXTRA invalid PRX handles, names and unsupported shared memory rejected");

    CHECK(SystemNative_ChMod("missing.ps4", 0644) == -1 && errno == ENOENT);
    CHECK(SystemNative_ChMod("eboot.bin", 0644) == -1 && errno == EROFS);
    const char *path = "/temp/extra-control.bin";
    intptr_t fd = SystemNative_Open(path, PAL_O_CREAT | PAL_O_EXCL | PAL_O_RDWR, 0666);
    CHECK(fd > 2);
    CHECK(SystemNative_FcntlGetFD(fd) == -1 && errno == ENOTSUP);
    CHECK(SystemNative_FcntlSetFD(fd, PAL_O_CLOEXEC) == -1 && errno == ENOTSUP);
    CHECK(SystemNative_FcntlSetIsNonBlocking(fd, 1) == -1 && errno == ENOTSUP);
    FileStatus status;
    // Native control on this Windows emulator reports 0777 regardless of the
    // requested mode. PAL success must mean the new permissions are visible.
    CHECK(!sceKernelFchmod((int)fd, 0644));
    CHECK(!SystemNative_FStat(fd, &status));
    printf("EXTRA raw fchmod requested=644 reported=%o\n", status.Mode & 0777);
    int result = SystemNative_FChMod(fd, 0644);
    CHECK((status.Mode & 0777) == 0644 ? result == 0 : result < 0 && errno == ENOTSUP);
    CHECK(!sceKernelChmod(path, 0666));
    CHECK(!SystemNative_Stat(path, &status));
    printf("EXTRA raw chmod requested=666 reported=%o\n", status.Mode & 0777);
    result = SystemNative_ChMod(path, 0666);
    CHECK((status.Mode & 0777) == 0666 ? result == 0 : result < 0 && errno == ENOTSUP);
    puts("EXTRA verified permission results");

    int32_t inet, inet6, uds, max;
    CHECK(!SystemNative_GetSocketAddressSizes(&inet, &inet6, &uds, &max));
    CHECK(inet == 16 && inet6 == 28 && max == 128);
    CHECK(SystemNative_GetMaximumAddressSize() == max);
    int32_t offset, size, addressSize;
    SystemNative_GetDomainSocketSizes(&offset, &size, &addressSize);
    CHECK(uds == addressSize && size + offset <= addressSize && size > 0);
    uint8_t storage[129] = {0};
    uint8_t *address = storage + 1; // deliberately unaligned
    uint16_t port;
    uint32_t ip4;
    CHECK(SystemNative_SetAddressFamily(address, 1, AddressFamily_AF_INET) == Error_EFAULT);
    CHECK(!SystemNative_SetAddressFamily(address, inet, AddressFamily_AF_INET));
    CHECK(!SystemNative_SetIPv4Address(address, inet, 0x0100007f));
    CHECK(!SystemNative_GetIPv4Address(address, inet, &ip4) && ip4 == 0x0100007f);
    CHECK(!SystemNative_SetPort(address, inet, 0x1234));
    CHECK(address[2] == 0x12 && address[3] == 0x34);
    CHECK(!SystemNative_GetPort(address, inet, &port) && port == 0x1234);

    uint8_t ip6[16] = {0xfe, 0x80}, check[16];
    uint32_t scope;
    CHECK(!SystemNative_SetAddressFamily(address, inet6, AddressFamily_AF_INET6));
    CHECK(!SystemNative_SetIPv6Address(address, inet6, ip6, 16, 7));
    CHECK(!SystemNative_GetIPv6Address(address, inet6, check, 16, &scope) && scope == 7);
    CHECK(!memcmp(check, ip6, 16));
    CHECK(SystemNative_GetPort(address, inet, &port) == Error_EFAULT);
    CHECK(SystemNative_SetIPv4Address(address, inet6, 0) == Error_EINVAL);
    puts("EXTRA IPv4 IPv6 sizes, bounds, port and scope ok");

    intptr_t socket = 0;
    CHECK(SystemNative_Socket(AddressFamily_AF_INET6, SocketType_SOCK_STREAM, 0, &socket) == Error_EAFNOSUPPORT);
    CHECK(socket == -1 && errno == EAFNOSUPPORT);
    CHECK(SystemNative_CreateNetworkChangeListenerSocket(&socket) == Error_ENOTSUP);
    CHECK(SystemNative_Connect(-1, address, inet6) == Error_EBADF);
    CHECK(SystemNative_Disconnect(-1) == Error_ENOTSUP);
    HostEntry entry;
    CHECK(!SystemNative_GetHostEntryForName((const uint8_t *)"localhost", 0, &entry));
    CHECK(entry.IPAddressCount == 1 && !memcmp(entry.IPAddressList->Address, "\x7f\0\0\1", 4));
    SystemNative_FreeHostEntry(&entry);
    CHECK(SystemNative_GetHostEntryForName((const uint8_t *)"localhost.invalid", 0, &entry) == GetAddrInfoErrorFlags_EAI_NONAME);
    CHECK(!entry.CanonicalName && !entry.IPAddressList);
    puts("EXTRA IPv4 resolution and unsupported family PASS");

    intptr_t queue;
    SocketEvent *events;
    CHECK(!SystemNative_CreateSocketEventPort(&queue));
    CHECK(!SystemNative_CreateSocketEventBuffer(8, &events));
    int flags = SocketEvents_SA_READ | SocketEvents_SA_WRITE;
    CHECK(SystemNative_TryChangeSocketEventRegistration(queue, fd, 0, flags, 1) == Error_EBADF);
    CHECK(!SystemNative_Socket(AddressFamily_AF_INET, SocketType_SOCK_DGRAM, 0, &socket));
    CHECK(!SystemNative_TryChangeSocketEventRegistration(queue, socket, 0, flags, 123));
    int32_t count = 8;
    CHECK(!SystemNative_WaitForSocketEvents(queue, events, &count) && count == 1);
    CHECK(events->Data == 123 && (events->Events & SocketEvents_SA_WRITE));
    CHECK(!SystemNative_TryChangeSocketEventRegistration(queue, socket, flags, 0, 123));
    CHECK(!SystemNative_Close(socket));
    CHECK(!SystemNative_Close(fd));
    CHECK(!SystemNative_FreeSocketEventBuffer(events));
    CHECK(!SystemNative_CloseSocketEventPort(queue));
    puts("EXTRA distinct file and socket handles, epoll wake and close PASS");
    puts("EXTRA PASS exit=0");
    return 0;
}
