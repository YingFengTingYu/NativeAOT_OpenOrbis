// .NET minipal primitives for a statically linked, x86-64 Orbis application.
#include <orbis/libkernel.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <minipal/mutex.h>
#include <minipal/memorybarrierprocesswide.h>
#include <minipal/ospagesize.h>
#include <minipal/random.h>
#include <minipal/thread.h>
#include <minipal/time.h>
#include "orbis_vm.h"

extern uint64_t SystemNative_GetUInt64OSThreadId(void);
extern void SystemNative_GetNonCryptographicallySecureRandomBytes(uint8_t *, int32_t);
extern int64_t SystemNative_GetSystemTimeAsTicks(void);

static void check(int rc, const char *call)
{
    if (rc) {
        fprintf(stderr, "OpenOrbis minipal: %s failed 0x%x\n", call, rc);
        abort();
    }
}
#define REQUIRE(call) check((call), #call)

uint32_t minipal_getpagesize(void) { return ORBIS_VM_PAGE_SIZE; }
PLATFORM_THREAD_LOCAL size_t minipal_cached_thread_id;
size_t minipal_get_current_thread_id_no_cache(void) { return SystemNative_GetUInt64OSThreadId(); }
int minipal_set_thread_name(pthread_t t, const char *name) { return scePthreadRename(t, name); }
int64_t minipal_hires_ticks(void) { return sceKernelGetProcessTimeCounter(); }
int64_t minipal_hires_tick_frequency(void) { return sceKernelGetProcessTimeCounterFrequency(); }
int64_t minipal_lowres_ticks(void) { return sceKernelGetProcessTime() / 1000; }
uint64_t minipal_get_system_time(void) { return SystemNative_GetSystemTimeAsTicks() + 116444736000000000ULL; }
void minipal_get_non_cryptographically_secure_random_bytes(uint8_t *p, int32_t count)
{
    SystemNative_GetNonCryptographicallySecureRandomBytes(p, count);
}

bool minipal_mutex_init(minipal_mutex *m)
{
    // libkernel returns an opaque handle, wider than the musl typedef in
    // OpenOrbis 0.5.4. tests/native/mutex.c checks this ABI independently.
    union { OrbisPthreadMutexattr attr; uintptr_t handle; } slot = {0};
    if (scePthreadMutexattrInit(&slot.attr)) return false;
    int rc = scePthreadMutexattrSettype(&slot.attr, PTHREAD_MUTEX_RECURSIVE);
    if (!rc) rc = scePthreadMutexInit(&m->_impl, &slot.attr, NULL);
    REQUIRE(scePthreadMutexattrDestroy(&slot.attr));
    return !rc;
}
void minipal_mutex_destroy(minipal_mutex *m) { REQUIRE(scePthreadMutexDestroy(&m->_impl)); }
void minipal_mutex_enter(minipal_mutex *m) { REQUIRE(scePthreadMutexLock(&m->_impl)); }
void minipal_mutex_leave(minipal_mutex *m) { REQUIRE(scePthreadMutexUnlock(&m->_impl)); }

void minipal_sleep(uint32_t ms)
{
    if (!ms) { scePthreadYield(); return; }
    uint64_t end = sceKernelGetProcessTime() + (uint64_t)ms * 1000;
    for (;;) {
        uint64_t now = sceKernelGetProcessTime();
        if (ms != UINT32_MAX && now >= end) return;
        uint32_t slice = ms == UINT32_MAX || end - now > 1000000 ? 1000000 : (uint32_t)(end - now);
        int rc = sceKernelUsleep(slice);
        if ((uint32_t)rc != ORBIS_KERNEL_ERROR_EINTR) REQUIRE(rc);
    }
}
bool minipal_switch_to_thread(uint32_t n)
{
    if (n && (n & 63) == 0) minipal_sleep(1);
    else scePthreadYield();
    return true;
}
void minipal_microdelay(uint32_t us, uint32_t *busy)
{
    if (us >= 100) {
        REQUIRE(sceKernelUsleep(us));
        if (busy) *busy = 0;
    } else {
        uint64_t start = sceKernelGetProcessTime();
        while (sceKernelGetProcessTime() - start < us) __builtin_ia32_pause();
        if (busy) *busy += us;
    }
}

// Follow the upstream fallback for Unix without membarrier. Changing the
// protection of a resident, touched page forces cross-core TLB invalidation.
// A fence on only the GC thread cannot order other mutators' stores.
static void *barrier_page;
static OrbisPthreadMutex barrier_lock;
bool minipal_initialize_memory_barrier_process_wide(void)
{
    if (barrier_page) return true;
    if (scePthreadMutexInit(&barrier_lock, NULL, NULL)) return false;
    if (sceKernelMapFlexibleMemory(&barrier_page, ORBIS_VM_PAGE_SIZE, ORBIS_KERNEL_PROT_CPU_RW, 0)) {
        REQUIRE(scePthreadMutexDestroy(&barrier_lock));
        return false;
    }
    return true;
}
void minipal_memory_barrier_process_wide(void)
{
    REQUIRE(scePthreadMutexLock(&barrier_lock));
    REQUIRE(sceKernelMprotect(barrier_page, ORBIS_VM_PAGE_SIZE, ORBIS_KERNEL_PROT_CPU_RW));
    __atomic_add_fetch((uint32_t *)barrier_page, 1, __ATOMIC_SEQ_CST);
    REQUIRE(sceKernelMprotect(barrier_page, ORBIS_VM_PAGE_SIZE, ORBIS_KERNEL_PROT_CPU_NONE));
    REQUIRE(scePthreadMutexUnlock(&barrier_lock));
}
