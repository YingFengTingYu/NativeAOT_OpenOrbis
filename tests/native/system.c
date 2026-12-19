// Guest-side conformance checks for the static System.Native implementation.
#include <orbis/libkernel.h>
#include <stdatomic.h>
#include <sys/time.h>
#include "pal_io.h"
#include "pal_threading.h"
#include "pal_environment.h"
#include "pal_runtimeinformation.h"
#include "pal_datetime.h"
#include "pal_time.h"
#include "pal_random.h"
#include "pal_memory.h"
#include "pal_log.h"

#define CHECK(expr) do { if (!(expr)) { printf("SYSTEM fail line=%d errno=%d: %s\n", __LINE__, errno, #expr); return __LINE__; } } while (0)

static LowLevelMonitor *gate;
static uint32_t child_id;
static int child_errno;
static int32_t signal_word;
static int32_t done;

static void *child(void *parameter)
{
    SystemNative_LowLevelMonitor_Acquire(gate);
    SystemNative_SetErrNo(EIO);
    child_errno = SystemNative_GetErrNo();
    child_id = SystemNative_TryGetUInt32OSThreadId();
    SystemNative_LowLevelMonitor_Signal_Release(gate);
    sceKernelUsleep(10000);
    __atomic_store_n(&signal_word, *(int *)parameter, __ATOMIC_RELEASE);
    SystemNative_LowLevelFutex_WakeByAddressSingle(&signal_word);
    __atomic_store_n(&done, 1, __ATOMIC_RELEASE);
    return NULL;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    puts("SYSTEM entered");
    CHECK(SystemNative_GetEnv("OPENORBIS_PROBE_UNSET") == NULL);
    void *p = SystemNative_AlignedAlloc(128, 128);
    CHECK(p && !((uintptr_t)p % 128));
    memset(p, 0x40, 128);
    p = SystemNative_AlignedRealloc(p, 256, 512);
    CHECK(p && !((uintptr_t)p % 256) && ((uint8_t *)p)[127] == 0x40);
    SystemNative_AlignedFree(p);
    char **environment = SystemNative_GetEnviron();
    CHECK(environment);
    SystemNative_FreeEnviron(environment);
    char version[80];
    int capacity = sizeof(version);
    CHECK(!SystemNative_GetUnixVersion(version, &capacity));
    CHECK(SystemNative_GetOSArchitecture() == 1 && !strncmp(version, "Orbis ", 6));
    ProcessCpuInformation cpu = {0};
    double util = SystemNative_GetCpuUtilization(&cpu);
    CHECK(util >= 0 && cpu.lastRecordedCurrentTime);
    CHECK(!sceKernelUsleep(3000));
    uint64_t previous = cpu.lastRecordedCurrentTime;
    CHECK(SystemNative_GetCpuUtilization(&cpu) >= 0 && cpu.lastRecordedCurrentTime > previous);
    CHECK(cpu.lastRecordedKernelTime || cpu.lastRecordedUserTime);
    puts("SYSTEM allocation env OS threadpool clocks ok");

    uint8_t random[257] = {0};
    SystemNative_GetNonCryptographicallySecureRandomBytes(random, sizeof(random));
    uint8_t zero[64] = {0};
    CHECK(memcmp(random, zero, 64) && memcmp(random + 192, zero, 64));
    CHECK(SystemNative_GetCryptographicallySecureRandomBytes(random, 1) == -1 && errno == ENOTSUP);
    int64_t start = SystemNative_GetTimestamp();
    int64_t tick = SystemNative_GetLowResolutionTimestamp();
    int64_t utc = SystemNative_GetSystemTimeAsTicks();
    CHECK(!sceKernelUsleep(10000));
    CHECK(SystemNative_GetTimestamp() > start + 1000000);
    CHECK(SystemNative_GetLowResolutionTimestamp() > tick);
    CHECK(utc > 10000000000000000LL && SystemNative_GetSystemTimeAsTicks() > utc);
    puts("SYSTEM monotonic UTC nonsecure-random ok; secure-random rejected");

    void *region = SystemNative_MMap(NULL, 0x400000, PAL_PROT_NONE,
                                    PAL_MAP_ANONYMOUS | PAL_MAP_PRIVATE, -1, 0);
    CHECK(region != NULL);
    CHECK(SystemNative_MProtect(region, 65536, PAL_PROT_READ | PAL_PROT_WRITE) == 0);
    ((volatile int *)region)[16000] = 707;
    CHECK(((volatile int *)region)[16000] == 707);
    CHECK(SystemNative_MProtect(region, 65536, PAL_PROT_EXEC) == -1 && errno == ENOTSUP);
    CHECK(SystemNative_MUnmap(region, 0x400000) == 0);
    puts("SYSTEM frozen heap mapping ok");

    gate = SystemNative_LowLevelMonitor_Create();
    CHECK(gate);
    SystemNative_LowLevelMonitor_Acquire(gate);
    CHECK(!SystemNative_LowLevelMonitor_TimedWait(gate, 3));
    CHECK(!SystemNative_LowLevelMonitor_TimedWait(gate, 0));
    int value = 42;
    uint32_t parent = SystemNative_TryGetUInt32OSThreadId();
    CHECK(parent != UINT32_MAX && parent == SystemNative_GetUInt64OSThreadId());
    CHECK(SystemNative_SchedGetCpu() >= 0);
    OrbisPthreadAttr attributes;
    uint64_t affinity = 0;
    CHECK(!scePthreadAttrInit(&attributes) && !scePthreadAttrGet(scePthreadSelf(), &attributes));
    CHECK(!scePthreadAttrGetaffinity(&attributes, &affinity));
    CHECK(!scePthreadAttrDestroy(&attributes));
    printf("SYSTEM affinity=0x%016llx cpumode=%d\n", (unsigned long long)affinity, sceKernelGetCpumode());
    CHECK(SystemNative_CreateThread(0, child, &value) == 1);
    SystemNative_SetErrNo(EACCES);
    while (!child_id)
        CHECK(SystemNative_LowLevelMonitor_TimedWait(gate, 2000));
    CHECK(child_id != UINT32_MAX && child_id != parent);
    CHECK(child_errno == EIO && SystemNative_GetErrNo() == EACCES);
    SystemNative_LowLevelMonitor_Release(gate);
    SystemNative_LowLevelMonitor_Destroy(gate);
    puts("SYSTEM detached worker id errno monitor ok");

    while (!__atomic_load_n(&signal_word, __ATOMIC_ACQUIRE))
        SystemNative_LowLevelFutex_WaitOnAddress(&signal_word, 0);
    CHECK(__atomic_load_n(&signal_word, __ATOMIC_ACQUIRE) == 42);
    CHECK(SystemNative_LowLevelFutex_WaitOnAddressTimeout(&signal_word, 0, 10));
    CHECK(!SystemNative_LowLevelFutex_WaitOnAddressTimeout(&signal_word, 42, 3));
    CHECK(__atomic_load_n(&done, __ATOMIC_ACQUIRE) == 1);
    puts("SYSTEM address wait signal timeout ok");
    extern int check_io(void);
    int io = check_io();
    if (io) return io;
    puts("SYSTEM PASS exit=0");
    return 0;
}
