#pragma once
#include <stddef.h>
#include <stdint.h>
#include <orbis/Net.h>

// The pinned OpenOrbis Net.h lacks parameter lists for epoll and errno.
// Use separate C identifiers for the public shadPS4 v.0.21.0 ABI
// (core/libraries/net/{net.h,net_types.h,net_error.h}).
typedef struct {
    uint32_t events, padding;
    uint64_t ident, data;
} NetEvent;
_Static_assert(sizeof(NetEvent) == 24 && offsetof(NetEvent, data) == 16, "SceNetEpollEvent");
_Static_assert(sizeof(OrbisNetSockaddr) == 16 && offsetof(OrbisNetSockaddr, sa_family) == 1, "SceNetSockaddr");
enum {
    NetAdd = 1, NetMod = 2, NetDel = 3,
    NetIn = 1, NetOut = 2, NetErr = 8, NetHup = 16,
    NetSocket = 0xffff, NetError = 0x1007, NetNonBlocking = 0x1200,
    NetSendTimeout = 0x1105, NetRecvTimeout = 0x1106
};
extern int net_epoll_create(const char *, int32_t) __asm__("sceNetEpollCreate");
extern int net_epoll_control(int, int, int, NetEvent *) __asm__("sceNetEpollControl");
extern int net_epoll_wait(int, NetEvent *, int, int) __asm__("sceNetEpollWait");
extern int net_epoll_destroy(int) __asm__("sceNetEpollDestroy");
extern int *net_errno_loc(void) __asm__("sceNetErrnoLoc");
