#include <stdint.h>
#include <stddef.h>

// System.Runtime.ThunkBlocks requests a new mapping under its own lock.
// Code and context data stay in separate ELF segments for the entire process.
static constexpr unsigned pageSize = 16384;
static constexpr unsigned pages = 8;
static constexpr unsigned slotSize = 16;
static constexpr unsigned slots = (pageSize - sizeof(void *)) / slotSize;
static_assert(slots == 1023);

extern "C" {
extern unsigned char orbis_thunk_code[pages * pageSize];
alignas(pageSize) unsigned char orbis_thunk_data[pages * pageSize];
__thread intptr_t tls_thunkData;
intptr_t RhGetCurrentThunkContext() { return tls_thunkData; }
int RhpGetThunkBlockSize() { return pageSize; }
int RhpGetThunkSize() { return slotSize; }
int RhpGetNumThunksPerBlock() { return slots; }
int RhpGetNumThunkBlocksPerMapping() { return 1; }

void *RhpGetThunkDataBlockAddress(void *code)
{
    uintptr_t offset = (uintptr_t)code - (uintptr_t)orbis_thunk_code;
    if (offset >= sizeof(orbis_thunk_code)) return nullptr;
    return orbis_thunk_data + (offset & ~(uintptr_t)(pageSize - 1));
}

void *RhpGetThunkStubsBlockAddress(void *data)
{
    uintptr_t offset = (uintptr_t)data - (uintptr_t)orbis_thunk_data;
    if (offset >= sizeof(orbis_thunk_data)) return nullptr;
    return orbis_thunk_code + (offset & ~(uintptr_t)(pageSize - 1));
}

int32_t RhAllocateThunksMapping(void **result)
{
    static unsigned next;
    if (!result) return (int32_t)0x80070057; // E_INVALIDARG
    *result = nullptr;
    if (next == pages) return (int32_t)0x80004005; // CoreLib reports PlatformNotSupportedException
    *result = orbis_thunk_code + pageSize * next++;
    return 0;
}
}
