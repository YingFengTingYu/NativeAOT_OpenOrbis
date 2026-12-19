// Non-privileged shadPS4 socket helpers. The shared address types are
// checked against OpenOrbis and the pinned emulator's layouts.
#include <stdint.h>
#include <stddef.h>
#include <orbis/_types/net.h>

typedef union OrbisNetEpollData {
    void *ptr;
    uint32_t data_u32;
    int32_t fd;
    uint64_t data_u64;
} OrbisNetEpollData;

typedef struct OrbisNetEpollEvent {
    uint32_t events, pad;
    uint64_t ident;
    OrbisNetEpollData data;
} OrbisNetEpollEvent;

typedef struct OrbisNetMemoryPoolStats {
    uint64_t pool_size, max_inuse_size, current_inuse_size;
    int32_t reserved;
} OrbisNetMemoryPoolStats;

typedef union OrbisNetAddrUnion {
    OrbisNetInAddr addr;
    uint8_t addr6[16];
} OrbisNetAddrUnion;

typedef struct OrbisNetResolverAddr {
    OrbisNetAddrUnion u;
    uint32_t af, pad[3];
} OrbisNetResolverAddr;

typedef struct OrbisNetResolverInfo {
    OrbisNetResolverAddr addrs[10];
    uint32_t records, recordsv4, pad[14];
} OrbisNetResolverInfo;

_Static_assert(sizeof(OrbisNetEpollEvent) == 24, "epoll event");
_Static_assert(sizeof(OrbisNetResolverInfo) == 384, "resolver result");
int32_t sceNetInit(void);
int32_t *sceNetErrnoLoc(void);
int32_t sceNetEpollCreate(const char *name, int32_t flags);
int32_t sceNetEpollControl(int32_t epoll, int32_t operation, int32_t fd, OrbisNetEpollEvent *request);
int32_t sceNetEpollWait(int32_t epoll, OrbisNetEpollEvent *events, int32_t count, int32_t timeoutMicros);
int32_t sceNetEpollAbort(int32_t epoll, int32_t flags);
int32_t sceNetEpollDestroy(int32_t epoll);
int32_t sceNetEtherNtostr(const OrbisNetEtherAddr *address, char *buffer, uint64_t size);
int32_t sceNetEtherStrton(const char *text, OrbisNetEtherAddr *address);
int32_t sceNetGetMemoryPoolStats(int32_t pool, OrbisNetMemoryPoolStats *stats);
int32_t sceNetPoolDestroy(int32_t pool);
void sceNetGetSystemTime(uint64_t *micros);
const char *sceNetInetNtop(int32_t family, const void *address, char *buffer, uint32_t size);
int32_t sceNetInetPtonEx(int32_t family, const char *text, void *address, int32_t flags);
int32_t sceNetResolverGetError(int32_t resolver, int32_t *status);
int32_t sceNetResolverStartAton(int32_t resolver, const OrbisNetInAddr *address,
                               char *name, int32_t capacity, int32_t timeout, int32_t retry, int32_t flags);
int32_t sceNetResolverStartNtoaMultipleRecords(int32_t resolver, const char *name,
                               OrbisNetResolverInfo *result, int32_t timeout, int32_t retry, int32_t flags);
int32_t sceNetResolverStartNtoaMultipleRecordsEx(int32_t resolver, const char *name,
                               OrbisNetResolverInfo *result, int32_t timeout, int32_t retry, int32_t flags);
int32_t sceNetUsleep(int32_t micros);
