#include "orbis_vm.h"
#include <orbis/libkernel.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define P ORBIS_VM_PAGE_SIZE
#define CHECK(x) do { if (!(x)) { printf("VM STRESS FAIL line=%d %s\n", __LINE__, #x); return 1; } } while (0)

static unsigned rng = 0xafa5cafe;
static unsigned rand32(void) {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return rng;
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    const size_t size = 8ULL << 30, align = 4 << 20;
    uint8_t *p = orbis_vm_reserve(size, align);
    CHECK(p && !(size % P));
    CHECK(!orbis_vm_commit(p, size));
    CHECK(orbis_vm_commit(p, P));
    CHECK(orbis_vm_commit(p + size - P, P));
    CHECK(orbis_vm_committed() == 2 * P);
    p[0] = 42; p[size-1] = 99;
    CHECK(p[0] == 42 && p[size-1] == 99);
    CHECK(orbis_vm_release(p + align, size - 2 * align));
    CHECK(!orbis_vm_commit(p, 2 * align));
    uint8_t *q = orbis_vm_reserve(align, align);
    CHECK(q && orbis_vm_commit(q, P));
    CHECK(orbis_vm_committed() == 3 * P);
    q[0] = 93;
    CHECK(p[0] == 42 && p[size-1] == 99 && q[0] == 93);
    CHECK(orbis_vm_release(p, align));
    CHECK(orbis_vm_release(p + size - align, align));
    CHECK(q[0] == 93 && orbis_vm_committed() == P);
    CHECK(orbis_vm_release(q, align));
    puts("VM STRESS 8 GiB virtual reservation + subrange reallocation passed");

    enum { N = 53 };
    uint8_t shadow[N] = {0};
    p = orbis_vm_reserve(N * P, 0);
    CHECK(p);
    for (int step = 0; step < 300; ++step) {
        unsigned start = rand32() % N;
        unsigned count = 1 + rand32() % (N - start);
        if (rand32() % 2) {
            CHECK(orbis_vm_commit(p + start * P, count * P));
            for (unsigned i = start; i < start + count; ++i) {
                CHECK(p[i * P] == shadow[i] && p[(i + 1) * P - 1] == shadow[i]);
                shadow[i] = 1 + rand32() % 254;
                memset(p + i * P, shadow[i], P);
            }
        } else {
            CHECK(orbis_vm_decommit(p + start * P, count * P));
            memset(shadow + start, 0, count);
        }
        size_t live = 0;
        for (int i = 0; i < N; ++i) {
            if (shadow[i]) {
                CHECK(p[i * P] == shadow[i] && p[(i + 1) * P - 1] == shadow[i]);
                live += P;
            }
        }
        CHECK(orbis_vm_committed() == live);
    }
    CHECK(orbis_vm_release(p, N * P) && !orbis_vm_committed());
    puts("VM STRESS PASS exit=0");
    return 0;
}
