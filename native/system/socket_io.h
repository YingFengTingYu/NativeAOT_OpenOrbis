#pragma once
#include <stdatomic.h>
#include "pal_io.h"

// Orbis assigns overlapping IDs to SceNet and libkernel. Keep sockets in
// a distinct, positive 32-bit range for SafeSocketHandle and PollEvent.
enum { SocketTag = 0x40000000 };
typedef struct {
    int (*close)(intptr_t);
    int (*blocking)(intptr_t, int *, int);
    int (*poll)(PollEvent *, uint32_t, int32_t, uint32_t *);
} OrbisSocketOps;
extern _Atomic(const OrbisSocketOps *) orbis_socket_ops;

static inline int is_socket_id(intptr_t fd)
{
    return fd >= SocketTag && fd <= INT32_MAX && atomic_load(&orbis_socket_ops) != NULL;
}
