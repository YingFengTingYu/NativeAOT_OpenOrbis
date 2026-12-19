#include <orbis/libkernel.h>
#include <minipal/time.h>
#include "common.h"
#include "gcenv.h"
#include "orbis_vm.h"

uint32_t g_pageSizeUnixInl = ORBIS_VM_PAGE_SIZE;
static size_t direct_pool;

bool GCToOSInterface::Initialize()
{
    direct_pool = sceKernelGetDirectMemorySize();
    return direct_pool != 0 && minipal_initialize_memory_barrier_process_wide();
}

void *GCToOSInterface::VirtualReserve(size_t size, size_t alignment, uint32_t flags, uint16_t node)
{
    if (flags != VirtualReserveFlags::None || node != NUMA_NODE_UNDEFINED) {
        errno = ENOTSUP;
        return nullptr;
    }
    return orbis_vm_reserve(size, alignment);
}
bool GCToOSInterface::VirtualRelease(void *address, size_t size) { return orbis_vm_release(address, size); }
bool GCToOSInterface::VirtualCommit(void *address, size_t size, uint16_t node)
{
    if (node != NUMA_NODE_UNDEFINED) { errno = ENOTSUP; return false; }
    return orbis_vm_commit(address, size);
}
bool GCToOSInterface::VirtualDecommit(void *address, size_t size) { return orbis_vm_decommit(address, size); }
bool GCToOSInterface::VirtualReset(void *address, size_t size, bool unlock)
{
    // Direct memory is resident and has no equivalent of MADV_FREE. A reset
    // may discard data but must leave the pages committed and writable.
    if (unlock || !address || size % ORBIS_VM_PAGE_SIZE) { errno = ENOTSUP; return false; }
    memset(address, 0, size);
    return true;
}
void *GCToOSInterface::VirtualReserveAndCommitLargePages(size_t, uint16_t) { errno = ENOTSUP; return nullptr; }
bool GCToOSInterface::SupportsWriteWatch() { return false; }
void GCToOSInterface::Sleep(uint32_t ms) { minipal_sleep(ms); }
void GCToOSInterface::YieldThread(uint32_t count) { minipal_switch_to_thread(count); }
void GCToOSInterface::DebugBreak() { __builtin_debugtrap(); }
uint32_t GCToOSInterface::GetTotalProcessorCount() { return g_RhNumberOfProcessors; }
uint32_t GCToOSInterface::GetMaxProcessorCount() { return g_RhNumberOfProcessors; }
size_t GCToOSInterface::GetCacheSizePerLogicalCpu(bool) { return 2 * 1024 * 1024; } // Shared L2 per Jaguar cluster.
size_t GCToOSInterface::GetVirtualMemoryLimit() { return 1ull << 40; }
uint64_t GCToOSInterface::GetPhysicalMemoryLimit(bool *restricted)
{
    if (restricted) *restricted = true;
    return direct_pool;
}
void GCToOSInterface::GetMemoryStatus(uint64_t limit, uint32_t *load, uint64_t *available, uint64_t *pageFile)
{
    // Orbis has no swap. Budget pressure against the actual committed GC
    // pages. Other users of Direct Memory can cause earlier allocation failure.
    if (!limit || limit > direct_pool) limit = direct_pool;
    uint64_t used = std::min<uint64_t>(orbis_vm_committed(), limit);
    if (available) *available = limit - used;
    if (pageFile) *pageFile = 0;
    if (load) *load = limit ? (uint32_t)(used * 100 / limit) : 100;
}
