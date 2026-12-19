// Test-only entropy for a trusted local shadPS4 process. The pinned emulator
// implements both SceRandom and /dev/urandom with std::rand(). Neither is an
// acceptable fallback for Guid.NewGuid, RandomNumberGenerator or WebSockets.
#include <orbis/libkernel.h>
#include <stdatomic.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include "orbis_net.h"
#include "pal_random.h"

enum { Block = 16384, TagLength = 32 };
static atomic_flag gate = ATOMIC_FLAG_INIT;
static int port, link_id = -1;
static uint8_t expected[TagLength];
static uint8_t pool[Block];
static int available;

// Only argv[0], supplied by the SDK launcher before runtime initialization,
// selects the provider. User arguments, app files and save data cannot opt in.
// The tag identifies this run. It is public and is never used as random data.
void OrbisConfigureLaunch(int argc, char **argv)
{
    const char prefix[] = "openorbis-host-v1:";
    if (argc < 1 || !argv || !argv[0] || strncmp(argv[0], prefix, sizeof(prefix)-1)) return;
    char *p = argv[0] + sizeof(prefix)-1;
    int number = 0;
    while (*p >= '0' && *p <= '9') {
        number = number * 10 + (*p++ - '0');
        if (number > 65535) return;
    }
    if (number < 1024 || *p++ != ':' || strlen(p) < TagLength+7 ||
        strncmp(p+TagLength, ":/app0/", 7)) return;
    memcpy(expected, p, TagLength);
    port = number;
    argv[0] = p + TagLength + 1;
}

static void wipe(uint8_t *p, int n)
{
    volatile uint8_t *bytes = p;
    while (n-- > 0) *bytes++ = 0;
}

static int receive_exact(uint8_t *dst, int length)
{
    while (length) {
        int n = sceNetRecv(link_id, dst, (size_t)length, 0);
        if (n <= 0 || n > length) return -1;
        dst += n;
        length -= n;
    }
    return 0;
}

static int connect_host(void)
{
    if (link_id >= 0) return 0;
    int target = port;
    port = 0; // One connection per launch. A lost peer cannot be replaced.
    if (!target || sceNetInit() != 0) return -1;
    link_id = sceNetSocket("dotnet-host-entropy", ORBIS_NET_AF_INET, ORBIS_NET_SOCK_STREAM, 6);
    if (link_id < 0) return -1;
    OrbisNetSockaddr remote = { .len = 16, .sa_family = ORBIS_NET_AF_INET,
        .sa_data = { (char)(target >> 8), (char)target, 127, 0, 0, 1 } };
    int us = 5000000;
    uint8_t tag[TagLength];
    return sceNetSetsockopt(link_id, NetSocket, NetRecvTimeout, &us, sizeof(us)) ||
           sceNetSetsockopt(link_id, NetSocket, NetSendTimeout, &us, sizeof(us)) ||
           sceNetConnect(link_id, &remote, sizeof(remote)) ||
           receive_exact(tag, sizeof(tag)) || memcmp(tag, expected, sizeof(tag));
}

int32_t SystemNative_GetCryptographicallySecureRandomBytes(uint8_t *buffer, int32_t length)
{
    if (length < 0 || (!buffer && length)) { errno = EINVAL; return -1; }
    if (!length) return 0;
    while (atomic_flag_test_and_set_explicit(&gate, memory_order_acquire)) sceKernelUsleep(50);
    int copied = 0;
    while (copied < length) {
        if (!available) {
            const uint8_t request = 1;
            if (connect_host() || sceNetSend(link_id, &request, 1, 0) != 1 ||
                receive_exact(pool, Block)) {
                if (link_id >= 0) sceNetSocketClose(link_id);
                link_id = -1;
                wipe(pool, Block);
                wipe(buffer, copied);
                atomic_flag_clear_explicit(&gate, memory_order_release);
                errno = ENOTSUP;
                return -1;
            }
            available = Block;
        }
        int n = length - copied < available ? length - copied : available;
        uint8_t *source = pool + Block - available;
        memcpy(buffer + copied, source, (size_t)n);
        wipe(source, n);
        copied += n;
        available -= n;
    }
    atomic_flag_clear_explicit(&gate, memory_order_release);
    return 0;
}
