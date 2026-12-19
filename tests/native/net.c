#include <stdio.h>
#include <string.h>
#include <errno.h>
#include "system/orbis_net.h"

#define CHECK(expr) do { if (!(expr)) { \
    printf("NET C FAIL line=%d %s net_errno=%d\n", __LINE__, #expr, *net_errno_loc()); \
    return 42; } } while (0)

static OrbisNetSockaddr loopback(void)
{
    return (OrbisNetSockaddr){ .len = 16, .sa_family = 2, .sa_data = {0,0,127,0,0,1} };
}

int main(void)
{
    CHECK(!sceNetInit());
    int server = sceNetSocket("tcp-listener", 2, 1, 6);
    int client = sceNetSocket("tcp-client", 2, 1, 6);
    int queue = net_epoll_create("net-probe", 0);
    CHECK(server >= 0 && client >= 0 && queue >= 0);
    OrbisNetSockaddr local = loopback(), from;
    unsigned size = sizeof(local);
    CHECK(!sceNetBind(server, &local, size));
    CHECK(!sceNetGetsockname(server, &local, &size) && size == 16 && local.sa_family == 2);
    CHECK(!sceNetListen(server, 2));
    int one = 1;
    CHECK(!sceNetSetsockopt(client, NetSocket, NetNonBlocking, &one, sizeof(one)));
    int rc = sceNetConnect(client, &local, size);
    printf("NET C server=%d client=%d epoll=%d connect=%08x\n", server, client, queue, rc);
    CHECK(!rc || *net_errno_loc() == EINPROGRESS || *net_errno_loc() == EAGAIN);
    NetEvent interest = {.events=NetOut, .data=0xcafe1234dead5678ULL}, ready;
    CHECK(!net_epoll_control(queue, NetAdd, client, &interest));
    CHECK(net_epoll_wait(queue, &ready, 1, 2000000) == 1);
    CHECK((ready.events & NetOut) && ready.data == interest.data && ready.ident == (uint64_t)client);
    int err = -1;
    unsigned n = sizeof(err);
    CHECK(!sceNetGetsockopt(client, NetSocket, NetError, &err, &n) && n == 4 && !err);
    int peer = sceNetAccept(server, &from, &size);
    CHECK(peer >= 0 && size == 16);
    interest.events = NetIn;
    CHECK(!net_epoll_control(queue, NetMod, client, &interest));
    CHECK(net_epoll_wait(queue, &ready, 1, 2000) == 0);
    char bytes[32];
    CHECK(sceNetRecv(client, bytes, sizeof(bytes), 0) < 0 && *net_errno_loc() == EAGAIN);
    CHECK(sceNetSend(peer, "reply", 5, 0) == 5);
    CHECK(net_epoll_wait(queue, &ready, 1, 2000000) == 1 && (ready.events & NetIn));
    CHECK(sceNetRecv(client, bytes, sizeof(bytes), 0) == 5 && !memcmp(bytes, "reply", 5));
    CHECK(sceNetSend(client, "ack", 3, 0) == 3);
    CHECK(sceNetRecv(peer, bytes, sizeof(bytes), 0) == 3 && !memcmp(bytes, "ack", 3));
    CHECK(!sceNetShutdown(peer, 1));
    CHECK(net_epoll_wait(queue, &ready, 1, 2000000) == 1);
    CHECK(sceNetRecv(client, bytes, sizeof(bytes), 0) == 0);
    CHECK(!net_epoll_control(queue, NetDel, client, NULL));
    CHECK(!net_epoll_destroy(queue));
    CHECK(!sceNetSocketClose(peer) && !sceNetSocketClose(client) && !sceNetSocketClose(server));
    puts("NET C TCP nonblocking connect/accept, epoll, bidirectional payload and EOF PASS");

    int sender = sceNetSocket("udp-sender", 2, 2, 17);
    int receiver = sceNetSocket("udp-receiver", 2, 2, 17);
    local = loopback();
    CHECK(sender >= 0 && receiver >= 0 && !sceNetBind(receiver, &local, size));
    CHECK(!sceNetGetsockname(receiver, &local, &size));
    CHECK(sceNetSendto(sender, "packet", 6, 0, &local, size) == 6);
    CHECK(sceNetRecvfrom(receiver, bytes, sizeof(bytes), 0, &from, &size) == 6);
    CHECK(from.sa_family == 2 && !memcmp(bytes, "packet", 6));
    CHECK(!sceNetSocketClose(sender) && !sceNetSocketClose(receiver));
    puts("NET C UDP loopback PASS");
    int v6 = sceNetSocket("test-v6", 28, 1, 6);
    printf("NET C AF_INET6 result=%08x errno=%d\n", v6, *net_errno_loc());
    if (v6 >= 0) CHECK(!sceNetSocketClose(v6));
    else CHECK(*net_errno_loc() == EPROTONOSUPPORT || *net_errno_loc() == EAFNOSUPPORT);
    puts("NET C PASS exit=0");
    return 0;
}
