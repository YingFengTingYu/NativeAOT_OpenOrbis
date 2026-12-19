// Independent ABI description for shadPS4 v.0.21.0. The timestamp is 64 bits.
#include <stdint.h>

typedef struct OrbisKeyboardData {
    int64_t timestamp;
    uint8_t reserved[8];
    uint32_t unk1, nkeys, locks, mods;
    uint16_t keycodes[32];
} OrbisKeyboardData;

// The emulator iterates all 512 SDL scancodes and doesn't cap writes at
// 32 keys. Pass a larger allocation for the out pointer, even in raw calls.
typedef struct OrbisKeyboardReadBuffer {
    OrbisKeyboardData state;
    uint16_t spill[512 - 32];
} OrbisKeyboardReadBuffer;
_Static_assert(__builtin_offsetof(OrbisKeyboardReadBuffer, state) == 0, "prefix");
_Static_assert(__builtin_offsetof(OrbisKeyboardReadBuffer, spill) == 32 + 2 * 32, "spill");
_Static_assert(sizeof(OrbisKeyboardReadBuffer) == 32 + 2 * 512, "keyboard scratch");
int32_t sceKeyboardReadState(int32_t handle, OrbisKeyboardReadBuffer *buffer);
