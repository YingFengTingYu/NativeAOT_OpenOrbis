#include "orbis_vm.h"
#include <orbis/libkernel.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define P ORBIS_VM_PAGE_SIZE
#define MiB (1024u * 1024u)
#define CHECK(x) do { if (!(x)) { printf("VM FAIL line=%d %s\n", __LINE__, #x); return 1; } } while (0)

/* OpenOrbis currently declares the two output *pointers* as scalars. */
extern int available_direct(off_t first, off_t end, size_t alignment, off_t *base, size_t *size)
    __asm__("sceKernelAvailableDirectMemorySize");

static bool check_mapping(void *p, bool committed) {
    OrbisKernelVirtualQueryInfo info = {0};
    return !sceKernelVirtualQuery(p, 0, &info, sizeof(info)) &&
           info.isCommitted == committed && info.isDirectMemory == committed &&
           !info.isFlexibleMemory && (!committed || info.unk05 == ORBIS_KERNEL_WB_ONION);
}

static bool zeroed(volatile uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; ++i)
        if (p[i]) return false;
    return true;
}

static void *worker(void *arg) {
    uint8_t *p = arg;
    for (unsigned i = 0; i < 10; ++i) {
        if (!orbis_vm_commit(p, 3 * P) || !zeroed(p, 3 * P))
            return NULL;
        memset(p, i + 1, 3 * P);
        if (!orbis_vm_decommit(p + P, P) || !orbis_vm_commit(p, 3 * P) ||
            !zeroed(p + P, P) || p[P - 1] != i + 1 || p[2 * P] != i + 1 ||
            !orbis_vm_decommit(p, 3 * P))
            return NULL;
    }
    return arg;
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    puts("VM entered");
    const size_t size = 512 * MiB, align = 4 * MiB;
    CHECK(!orbis_vm_reserve(0, 0));
    CHECK(!orbis_vm_reserve(P - 1, 0));
    CHECK(!orbis_vm_reserve(P, 3 * P));
    CHECK(!orbis_vm_reserve(SIZE_MAX - (P - 1), 0));
    uint8_t *p = orbis_vm_reserve(size, align);
    CHECK(p && !((uintptr_t)p % align) && !orbis_vm_committed());
    CHECK(check_mapping(p, false) && check_mapping(p + size - P, false));
    CHECK(!orbis_vm_commit(p + 1, P) && !orbis_vm_commit(p, 0));
    CHECK(!orbis_vm_commit(p, SIZE_MAX - (P - 1)));
    CHECK(!orbis_vm_commit(p + size - P, 2 * P));
    CHECK(orbis_vm_commit(p + 2 * P, 4 * P));
    CHECK(orbis_vm_committed() == 4 * P && check_mapping(p + 2 * P, true));
    memset(p + 2 * P, 0xa5, 4 * P);
    CHECK(orbis_vm_commit(p, 8 * P));
    CHECK(orbis_vm_committed() == 8 * P);
    CHECK(zeroed(p, 2 * P) && zeroed(p + 6 * P, 2 * P));
    CHECK(p[2 * P] == 0xa5 && p[6 * P - 1] == 0xa5);
    CHECK(orbis_vm_decommit(p + 3 * P, 2 * P));
    CHECK(orbis_vm_decommit(p + 3 * P, 2 * P));
    CHECK(orbis_vm_committed() == 6 * P && check_mapping(p + 3 * P, false));
    CHECK(orbis_vm_commit(p + 3 * P, 2 * P));
    CHECK(zeroed(p + 3 * P, 2 * P) && p[3 * P - 1] == 0xa5 && p[5 * P] == 0xa5);
    CHECK(orbis_vm_decommit(p, size) && !orbis_vm_committed());
    puts("VM reservation, overlap, idempotence and zero-fill passed");

    printf("VM committing 512 MiB direct, direct limit=%zu\n", sceKernelGetDirectMemorySize());
    CHECK(orbis_vm_commit(p, size) && orbis_vm_committed() == size);
    for (size_t i = 0; i < size; i += P) {
        CHECK(p[i] == 0 && p[i + P - 1] == 0);
        p[i] = 0x62;
        p[i + P - 1] = 0x83;
    }
    CHECK(check_mapping(p + size - P, true));
    CHECK(orbis_vm_release(p + align, align) && orbis_vm_committed() == size - align);
    CHECK(!orbis_vm_release(p + align, align) && !orbis_vm_commit(p, size));
    CHECK(p[align - 1] == 0x83 && p[2 * align] == 0x62);
    CHECK(orbis_vm_release(p, align));
    CHECK(orbis_vm_release(p + 2 * align, size - 2 * align) && !orbis_vm_committed());
    CHECK(!orbis_vm_decommit(p, P));
    puts("VM 512 MiB full commit, all pages touched, split release passed");

    OrbisPthread threads[4];
    p = orbis_vm_reserve(12 * P, 0);
    CHECK(p);
    for (int i = 0; i < 4; ++i)
        CHECK(!scePthreadCreate(&threads[i], NULL, worker, p + i * 3 * P, "vm-test"));
    for (int i = 0; i < 4; ++i) {
        void *result = NULL;
        CHECK(!scePthreadJoin(threads[i], &result) && result == p + i * 3 * P);
    }
    CHECK(!orbis_vm_committed() && orbis_vm_release(p, 12 * P));
    puts("VM concurrent commit/decommit passed");

    /* Reserve, but never map or touch, all but one available physical page.
     * The commit below must map page 0, fail on pages 2-3 and undo only page 0. */
    off_t limit = (off_t)sceKernelGetDirectMemorySize();
    off_t original_base, available_base, hold, after_base;
    size_t original_size, available, after_size;
    CHECK(!available_direct(0, limit, P, &original_base, &original_size));
    p = orbis_vm_reserve(4 * P, 0);
    CHECK(p && orbis_vm_commit(p + P, P));
    p[P] = 0x91;
    CHECK(!available_direct(0, limit, P, &available_base, &available));
    CHECK(available >= 8 * P);
    CHECK(!sceKernelAllocateDirectMemory(available_base, limit, available - P, P,
                                         ORBIS_KERNEL_WB_ONION, &hold));
    CHECK(!orbis_vm_commit(p, 4 * P));
    CHECK(orbis_vm_committed() == P && p[P] == 0x91);
    CHECK(check_mapping(p, false) && check_mapping(p + P, true) && check_mapping(p + 2 * P, false));
    CHECK(!available_direct(0, limit, P, &after_base, &after_size) && after_size == P);

    /* One more page in a separate physical extent must satisfy a two-page commit. */
    CHECK(!sceKernelReleaseDirectMemory(hold + P, P));
    CHECK(orbis_vm_commit(p + 2 * P, 2 * P) && orbis_vm_committed() == 3 * P);
    CHECK(zeroed(p + 2 * P, 2 * P) && p[P] == 0x91);
    CHECK(!sceKernelReleaseDirectMemory(hold, P));
    CHECK(!sceKernelReleaseDirectMemory(hold + 2 * P, available - 3 * P));
    CHECK(orbis_vm_release(p, 4 * P) && !orbis_vm_committed());
    CHECK(!available_direct(0, limit, P, &after_base, &after_size));
    CHECK(after_base == original_base && after_size == original_size);
    puts("VM direct pool exhaustion rollback, fragmented commit and physical release passed");
    puts("VM PASS exit=0");
    return 0;
}
