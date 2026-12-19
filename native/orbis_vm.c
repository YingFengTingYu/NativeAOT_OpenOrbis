#include "orbis_vm.h"
#include <orbis/libkernel.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

/* Each page stores its physical page number + 1. A commit marks new pages
 * pending so allocation failure can roll back without destroying old contents.
 * Metadata for a 512 MiB reservation costs 128 KiB. No allocations are needed
 * during commit, decommit, or release. */
#define PAGE ORBIS_VM_PAGE_SIZE
#define RESERVED 0u
#define RELEASED UINT32_MAX
#define PENDING 0x80000000u

typedef struct Reservation {
    struct Reservation *next;
    uintptr_t base;
    size_t count, live;
    uint32_t pages[];
} Reservation;

static Reservation *regions;
static OrbisPthreadMutex mutex;
static size_t committed;

static void unlock(void) {
    if (scePthreadMutexUnlock(&mutex) != 0)
        abort();
}

size_t orbis_vm_committed(void) {
    if (scePthreadMutexLock(&mutex) != 0)
        abort();
    size_t bytes = committed;
    unlock();
    return bytes;
}

void *orbis_vm_reserve(size_t size, size_t alignment) {
    if (!size || size > PTRDIFF_MAX || size % PAGE ||
        (alignment & (alignment - 1)) || alignment > 0x80000000u)
        return NULL;
    if (alignment < PAGE)
        alignment = PAGE;
    void *base = NULL;
    if (sceKernelReserveVirtualRange(&base, size, 0, alignment) != 0)
        return NULL;
    size_t count = size / PAGE;
    Reservation *r = calloc(1, sizeof(*r) + count * sizeof(uint32_t));
    if (!r || !base || (uintptr_t)base % alignment || scePthreadMutexLock(&mutex) != 0) {
        free(r);
        if (sceKernelMunmap(base, size) != 0)
            abort();
        return NULL;
    }
    r->base = (uintptr_t)base;
    r->live = r->count = count;
    r->next = regions;
    regions = r;
    unlock();
    return base;
}

/* Caller holds mutex. A released hole can belong to a newer reservation. */
static Reservation **find_range(void *base, size_t size, size_t *first) {
    uintptr_t address = (uintptr_t)base;
    if (!address || address % PAGE || !size || size % PAGE || size > UINTPTR_MAX - address)
        return NULL;
    for (Reservation **link = &regions; *link; link = &(*link)->next) {
        Reservation *r = *link;
        size_t index = (address - r->base) / PAGE;
        if (index >= r->count || size / PAGE > r->count - index)
            continue;
        size_t end = index + size / PAGE;
        size_t i = index;
        while (i < end && r->pages[i] != RELEASED)
            ++i;
        if (i == end) {
            *first = index;
            return link;
        }
    }
    return NULL;
}

static bool map_at(void *base, size_t size, off_t physical) {
    void *address = base;
    if (sceKernelMapDirectMemory(&address, size, ORBIS_KERNEL_PROT_CPU_RW,
                                 MAP_FIXED, physical, PAGE) != 0)
        return false;
    if (address != base)
        abort();
    return true;
}

/* Replace mappings in-place before returning their physical backing. An
 * unmap followed by a separate reserve could race another native allocator. */
static bool drop(Reservation *r, size_t i, size_t end, bool pending_only) {
    while (i < end) {
        uint32_t page = r->pages[i];
        if (page == RESERVED || (pending_only && !(page & PENDING))) {
            ++i;
            continue;
        }
        size_t next = i + 1;
        while (next < end && r->pages[next] == page + (next - i))
            ++next;
        size_t length = (next - i) * PAGE;
        off_t physical = (off_t)((page & ~PENDING) - 1) * PAGE;
        void *base = (void *)(r->base + i * PAGE);
        void *address = base;
        if (sceKernelReserveVirtualRange(&address, length, MAP_FIXED, PAGE) != 0)
            return false;
        if (address != base)
            abort();
        if (sceKernelReleaseDirectMemory(physical, length) != 0) {
            if (!map_at(base, length, physical))
                abort();
            return false;
        }
        memset(&r->pages[i], 0, (next - i) * sizeof(uint32_t));
        committed -= length;
        i = next;
    }
    return true;
}

static bool commit_range(Reservation *r, size_t first, size_t end) {
    off_t limit = (off_t)sceKernelGetDirectMemorySize();
    if (limit <= 0 || (uint64_t)limit / PAGE >= PENDING - 1 ||
        end - first > (uint64_t)limit / PAGE)
        return false;
    for (size_t i = first; i < end;) {
        if (r->pages[i] != RESERVED) {
            ++i;
            continue;
        }
        size_t next = i + 1;
        while (next < end && r->pages[next] == RESERVED)
            ++next;
        size_t pages = next - i;
        while (i < next) {
            if (pages > next - i)
                pages = next - i;
            off_t physical;
            while (sceKernelAllocateDirectMemory(0, limit, pages * PAGE, PAGE,
                                                 ORBIS_KERNEL_WB_ONION, &physical) != 0) {
                /* A fragmented physical pool can still back a contiguous virtual range. */
                if (pages == 1)
                    goto rollback;
                pages /= 2;
            }
            void *address = (void *)(r->base + i * PAGE);
            if (!map_at(address, pages * PAGE, physical)) {
                if (sceKernelReleaseDirectMemory(physical, pages * PAGE) != 0)
                    abort();
                goto rollback;
            }
            /* Direct memory may contain data from its previous owner. */
            memset(address, 0, pages * PAGE);
            committed += pages * PAGE;
            for (size_t j = 0; j < pages; ++j)
                r->pages[i++] = PENDING | (uint32_t)(physical / PAGE + j + 1);
        }
    }
    for (size_t i = first; i < end; ++i)
        r->pages[i] &= ~PENDING;
    return true;
rollback:
    if (!drop(r, first, end, true))
        abort();
    return false;
}

enum Operation { COMMIT, DECOMMIT, RELEASE };

static bool update(void *base, size_t size, enum Operation op) {
    if (scePthreadMutexLock(&mutex) != 0)
        return false;
    size_t first;
    Reservation **link = find_range(base, size, &first);
    bool ok = false;
    if (link) {
        Reservation *r = *link;
        size_t count = size / PAGE;
        ok = op == COMMIT ? commit_range(r, first, first + count)
                          : drop(r, first, first + count, false);
        if (ok && op == RELEASE) {
            ok = sceKernelMunmap(base, size) == 0;
            if (ok) {
                memset(&r->pages[first], 0xff, count * sizeof(uint32_t));
                r->live -= count;
                if (!r->live) {
                    *link = r->next;
                    free(r);
                }
            }
        }
    }
    unlock();
    return ok;
}

bool orbis_vm_commit(void *base, size_t size) { return update(base, size, COMMIT); }
bool orbis_vm_decommit(void *base, size_t size) { return update(base, size, DECOMMIT); }
bool orbis_vm_release(void *base, size_t size) { return update(base, size, RELEASE); }
