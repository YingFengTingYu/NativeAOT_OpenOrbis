// Static .NET 11 System.Native ABI for OpenOrbis x86-64.
#include <orbis/libkernel.h>
#include <stdatomic.h>
#include <sys/time.h>

#include "pal_io.h"
#include "pal_threading.h"
#include "pal_environment.h"
#include "pal_datetime.h"
#include "pal_time.h"
#include "pal_random.h"
#include "pal_memory.h"
#include "pal_log.h"

// Use the matching runtime's ABI definitions and portable implementations.
// The OpenOrbis CRT provides errno via libkernel's per-thread __error().
#include "pal_errno.c"
#include "pal_log.c"
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunknown-warning-option"
#include "pal_memory.c"
#pragma clang diagnostic pop

char *SystemNative_GetEnv(const char *variable)
{
    return getenv(variable);
}

static int kernel_error(int error)
{
    if (error == 0)
        return 0;
    errno = ((uint32_t)error >> 16) == 0x8002 ? error & 0xffff : EIO;
    return -1;
}

// A failed operation with no error channel must not let managed code proceed
// as if it held the mutex or had received a signal.
static void require_ok(int rc, const char *operation)
{
    if (rc) {
        fprintf(stderr, "OpenOrbis System.Native: %s failed (%08x)\n", operation, (unsigned)rc);
        fflush(stderr);
        abort();
    }
}
#define REQUIRED(call) require_ok((call), #call)

void SystemNative_Exit(int32_t exitCode) { exit(exitCode); }
void SystemNative_Abort(void) { abort(); }

int64_t SystemNative_GetTimestamp(void)
{
    return (int64_t)sceKernelGetProcessTime() * 1000; // Stopwatch ticks are ns
}

int64_t SystemNative_GetLowResolutionTimestamp(void)
{
    return (int64_t)(sceKernelGetProcessTime() / 1000); // milliseconds
}

int64_t SystemNative_GetSystemTimeAsTicks(void)
{
    OrbisKernelTimeval tv;
    REQUIRED(sceKernelGettimeofday(&tv));
    return (int64_t)tv.tv_sec * 10000000 + tv.tv_usec * 10; // 100-ns Unix ticks
}

// The SDK header has only an untyped placeholder. The open ABI accepts <=64 bytes.
extern int32_t sceRandomGetRandomNumber(uint8_t *buffer, size_t size);

void SystemNative_GetNonCryptographicallySecureRandomBytes(uint8_t *buffer, int32_t length)
{
    if (length < 0 || (!buffer && length))
        require_ok(EINVAL, "random buffer");
    while (length > 0) {
        int block = length > 64 ? 64 : length;
        REQUIRED(sceRandomGetRandomNumber(buffer, (size_t)block));
        buffer += block;
        length -= block;
    }
}

int32_t SystemNative_GetCryptographicallySecureRandomBytes(uint8_t *buffer, int32_t length)
{
    // shadPS4 v.0.21.0 implements libSceRandom with std::rand. Never pass that
    // off as secure entropy. The CoreLib wrapper throws on this return code.
    (void)buffer;
    (void)length;
    errno = ENOTSUP;
    return -1;
}

int32_t SystemNative_SchedGetCpu(void)
{
    int32_t cpu = sceKernelGetCurrentCpu();
    return cpu < 0 ? -1 : cpu;
}

uint32_t SystemNative_TryGetUInt32OSThreadId(void)
{
    int32_t id = scePthreadGetthreadid();
    return id > 0 ? (uint32_t)id : UINT32_MAX;
}

uint64_t SystemNative_GetUInt64OSThreadId(void)
{
    uint32_t id = SystemNative_TryGetUInt32OSThreadId();
    return id == UINT32_MAX ? (uintptr_t)scePthreadSelf() : id;
}

enum { PageSize = 16384 };

int32_t SystemNative_CreateThread(uintptr_t stackSize, void *(*start)(void *), void *parameter)
{
    if (!start || stackSize > SIZE_MAX - (PageSize - 1)) {
        errno = EINVAL;
        return 0;
    }
    // Round explicit sizes to Orbis pages. Use a stack large enough for
    // reverse P/Invoke into a managed Thread.Start delegate by default.
    if (!stackSize)
        stackSize = 2 * 1024 * 1024;
    if (stackSize < 64 * 1024)
        stackSize = 64 * 1024;
    stackSize = (stackSize + PageSize - 1) & ~(uintptr_t)(PageSize - 1);
    OrbisPthreadAttr attr;
    OrbisPthread thread;
    if (kernel_error(scePthreadAttrInit(&attr)))
        return 0;
    int rc = scePthreadAttrSetdetachstate(&attr, ORBIS_PTHREAD_CREATE_DETACHED);
    if (!rc)
        rc = scePthreadAttrSetstacksize(&attr, stackSize);
    if (!rc)
        rc = scePthreadCreate(&thread, &attr, start, parameter, "dotnet");
    REQUIRED(scePthreadAttrDestroy(&attr));
    return kernel_error(rc) == 0;
}

struct LowLevelMonitor {
    OrbisPthreadMutex mutex;
    OrbisPthreadCond cond;
};

LowLevelMonitor *SystemNative_LowLevelMonitor_Create(void)
{
    LowLevelMonitor *m = calloc(1, sizeof(*m));
    if (!m)
        return NULL;
    int rc = scePthreadMutexInit(&m->mutex, NULL, NULL);
    if (!rc) {
        rc = scePthreadCondInit(&m->cond, NULL, NULL);
        if (!rc)
            return m;
        REQUIRED(scePthreadMutexDestroy(&m->mutex));
    }
    free(m);
    kernel_error(rc);
    return NULL;
}

void SystemNative_LowLevelMonitor_Destroy(LowLevelMonitor *m)
{
    REQUIRED(scePthreadCondDestroy(&m->cond));
    REQUIRED(scePthreadMutexDestroy(&m->mutex));
    free(m);
}

void SystemNative_LowLevelMonitor_Acquire(LowLevelMonitor *m)
{
    REQUIRED(scePthreadMutexLock(&m->mutex));
}

void SystemNative_LowLevelMonitor_Release(LowLevelMonitor *m)
{
    REQUIRED(scePthreadMutexUnlock(&m->mutex));
}

void SystemNative_LowLevelMonitor_Wait(LowLevelMonitor *m)
{
    REQUIRED(scePthreadCondWait(&m->cond, &m->mutex));
}

static int timed_wait(OrbisPthreadCond *condition, OrbisPthreadMutex *mutex, int32_t milliseconds)
{
    if (milliseconds < 0)
        require_ok(EINVAL, "negative monitor timeout");
    uint64_t remaining = (uint64_t)milliseconds * 1000;
    // Orbis expects relative microseconds in a 32-bit field.
    do {
        uint32_t slice = remaining > UINT32_MAX ? UINT32_MAX : (uint32_t)remaining;
        int rc = scePthreadCondTimedwait(condition, mutex, slice);
        if ((uint32_t)rc != ORBIS_KERNEL_ERROR_ETIMEDOUT) {
            require_ok(rc, "scePthreadCondTimedwait");
            return 1;
        }
        remaining -= slice;
    } while (remaining);
    return 0;
}

int32_t SystemNative_LowLevelMonitor_TimedWait(LowLevelMonitor *m, int32_t milliseconds)
{
    return timed_wait(&m->cond, &m->mutex, milliseconds);
}

void SystemNative_LowLevelMonitor_Signal_Release(LowLevelMonitor *m)
{
    REQUIRED(scePthreadCondSignal(&m->cond));
    SystemNative_LowLevelMonitor_Release(m);
}

// The IL framework can use compare-and-wait even on the Unix x64 ABI. Serialize
// the compare, queue registration and wake on one mutex. Each queued waiter
// owns its own condition variable, so different addresses never steal a wake.
typedef struct Waiter {
    int32_t *address;
    OrbisPthreadCond cond;
    struct Waiter *next;
    bool signaled;
} Waiter;

static _Atomic(LowLevelMonitor *) queueLock;
static Waiter *waiters;

static LowLevelMonitor *lock_waiters(void)
{
    LowLevelMonitor *lock = atomic_load(&queueLock);
    if (!lock) {
        LowLevelMonitor *candidate = SystemNative_LowLevelMonitor_Create();
        if (!candidate)
            require_ok(ENOMEM, "wait queue lock");
        if (atomic_compare_exchange_strong(&queueLock, &lock, candidate))
            lock = candidate;
        else
            SystemNative_LowLevelMonitor_Destroy(candidate);
    }
    SystemNative_LowLevelMonitor_Acquire(lock);
    return lock;
}

static int wait_on_address(int32_t *address, int32_t comparand, int32_t milliseconds)
{
    LowLevelMonitor *lock = lock_waiters();
    int woke = 1;
    if (__atomic_load_n(address, __ATOMIC_ACQUIRE) == comparand) {
        Waiter waiter = { .address = address };
        REQUIRED(scePthreadCondInit(&waiter.cond, NULL, NULL));
        Waiter **tail = &waiters;
        while (*tail)
            tail = &(*tail)->next;
        *tail = &waiter;
        if (milliseconds == -1)
            REQUIRED(scePthreadCondWait(&waiter.cond, &lock->mutex));
        else
            woke = timed_wait(&waiter.cond, &lock->mutex, milliseconds) || waiter.signaled;
        Waiter **link = &waiters;
        while (*link != &waiter)
            link = &(*link)->next;
        *link = waiter.next;
        REQUIRED(scePthreadCondDestroy(&waiter.cond));
    }
    SystemNative_LowLevelMonitor_Release(lock);
    return woke;
}

void SystemNative_LowLevelFutex_WaitOnAddress(int32_t *address, int32_t comparand)
{
    wait_on_address(address, comparand, -1);
}

int32_t SystemNative_LowLevelFutex_WaitOnAddressTimeout(int32_t *address, int32_t comparand,
                                                       int32_t milliseconds)
{
    return wait_on_address(address, comparand, milliseconds);
}

void SystemNative_LowLevelFutex_WakeByAddressSingle(int32_t *address)
{
    LowLevelMonitor *lock = lock_waiters();
    for (Waiter *w = waiters; w; w = w->next) {
        if (w->address == address && !w->signaled) {
            w->signaled = true;
            REQUIRED(scePthreadCondSignal(&w->cond));
            break;
        }
    }
    SystemNative_LowLevelMonitor_Release(lock);
}

// FrozenObjectHeapManager reserves private anonymous segments with PROT_NONE,
// then changes protection in 64 KiB chunks. Use flexible mappings so mprotect
// works on real mapped pages. Refuse unsupported backing files and executable
// mappings instead of treating them as ordinary heap memory.
static size_t page_length(uint64_t length)
{
    if (!length || length > SIZE_MAX - (PageSize - 1)) {
        errno = EINVAL;
        return 0;
    }
    return (length + PageSize - 1) & ~(size_t)(PageSize - 1);
}

void *SystemNative_MMap(void *address, uint64_t length, int32_t protection, int32_t flags,
                        intptr_t fd, int64_t offset)
{
    if (flags != (PAL_MAP_PRIVATE | PAL_MAP_ANONYMOUS) || fd != -1 || offset != 0 ||
        (protection & ~(PAL_PROT_READ | PAL_PROT_WRITE))) {
        errno = ENOTSUP;
        return NULL;
    }
    size_t bytes = page_length(length);
    if (!bytes || kernel_error(sceKernelMapFlexibleMemory(&address, bytes, protection, 0)))
        return NULL;
    return address;
}

int32_t SystemNative_MProtect(void *address, uint64_t length, int32_t protection)
{
    if (protection & ~(PAL_PROT_READ | PAL_PROT_WRITE)) {
        errno = ENOTSUP;
        return -1;
    }
    if ((uintptr_t)address % PageSize) {
        errno = EINVAL;
        return -1;
    }
    size_t bytes = page_length(length);
    return bytes ? kernel_error(sceKernelMprotect(address, bytes, protection)) : -1;
}

int32_t SystemNative_MUnmap(void *address, uint64_t length)
{
    if ((uintptr_t)address % PageSize) {
        errno = EINVAL;
        return -1;
    }
    size_t bytes = page_length(length);
    return bytes ? kernel_error(sceKernelMunmap(address, bytes)) : -1;
}

// libkernel.h declares this name without a typed prototype. Bind its actual
// return type and arguments without changing the SDK header.
extern int32_t orbis_clock_gettime(uint32_t id, OrbisKernelTimespec *time)
    __asm__("sceKernelClockGettime");

static uint64_t process_ticks(uint32_t clock)
{
    OrbisKernelTimespec t;
    REQUIRED(orbis_clock_gettime(clock, &t));
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

double SystemNative_GetCpuUtilization(ProcessCpuInformation *previous)
{
    // shadPS4 v.0.21.0 maps Orbis clocks 1/2 to process user/kernel times.
    // The thread pool divides the aggregate percentage by ProcessorCount.
    uint64_t user = process_ticks(1), kernel = process_ticks(2);
    uint64_t now = (uint64_t)SystemNative_GetTimestamp();
    double usage = 0;
    if (now > previous->lastRecordedCurrentTime && user >= previous->lastRecordedUserTime &&
        kernel >= previous->lastRecordedKernelTime) {
        uint64_t active = (user - previous->lastRecordedUserTime) +
                          (kernel - previous->lastRecordedKernelTime);
        usage = (double)active * 100.0 / (double)(now - previous->lastRecordedCurrentTime);
    }
    *previous = (ProcessCpuInformation){ now, kernel, user };
    return usage;
}

char **SystemNative_GetEnviron(void)
{
    // Managed callers own the snapshot until FreeEnviron. The guest CRT can
    // have no initial environment at all.
    extern char **environ;
    size_t count = 0;
    if (environ)
        while (environ[count]) ++count;
    char **copy = calloc(count + 1, sizeof(*copy));
    if (copy) {
        for (size_t i = 0; i < count; ++i) {
            copy[i] = strdup(environ[i]);
            if (!copy[i]) {
                SystemNative_FreeEnviron(copy);
                return NULL;
            }
        }
    }
    return copy;
}

void SystemNative_FreeEnviron(char **copy)
{
    if (copy)
        for (char **entry = copy; *entry; ++entry)
            free(*entry);
    free(copy);
}

#include "pal_runtimeinformation.h"

char *SystemNative_GetUnixRelease(void)
{
    OrbisKernelSwVersion sw = { .Size = sizeof(sw) };
    if (kernel_error(sceKernelGetSystemSwVersion(&sw))) return NULL;
    sw.VersionString[sizeof(sw.VersionString) - 1] = '\0';
    const char *text = sw.VersionString;
    while (*text == ' ') ++text;
    if (!*text) {
        errno = EIO;
        return NULL;
    }
    return strdup(text);
}

int32_t SystemNative_GetUnixVersion(char *version, int *capacity)
{
    char *release = SystemNative_GetUnixRelease();
    if (!release) return -1;
    int n = snprintf(version, (size_t)*capacity, "Orbis %s", release);
    free(release);
    if (n < 0) return -1;
    if (n >= *capacity) {
        *capacity = n + 1;
        return -1;
    }
    return 0;
}

int32_t SystemNative_GetOSArchitecture(void)
{
#if defined(__x86_64__)
    return 1; // System.Runtime.InteropServices.Architecture.X64
#else
#error "OpenOrbis requires the x86-64 ABI"
#endif
}

