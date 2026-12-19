#pragma once
#include <stdint.h>
#include <stddef.h>

// Public shadPS4 v.0.21.0 kernel/threads/exception{,_codes}.h. Only the
// documented prefix of the guest context is read. OpenOrbis's musl
// signal.h describes a different platform's ucontext and SA_SIGINFO.
enum { OrbisFpe = 8, OrbisSegv = 11, OrbisInfo = 0x40, OrbisOverflow = 1, OrbisDivide = 2 };
typedef struct {
    uint8_t mask_and_padding[64];
    uint64_t onstack, rdi, rsi, rdx, rcx, r8, r9, rax, rbx, rbp, r10, r11, r12, r13, r14, r15;
    uint64_t trap_and_segments, address, flags_and_segments, error, rip, cs, rflags, rsp;
} OrbisContextPrefix;
typedef struct {
    int32_t signal, error, code, pid, uid, status;
    uintptr_t instruction;
} OrbisSignalPrefix;
typedef void (*OrbisSignalCallback)(int, OrbisSignalPrefix *, OrbisContextPrefix *);
typedef struct {
    OrbisSignalCallback handler;
    int32_t flags;
    uint32_t mask[4];
} OrbisSignalAction;
#ifdef __cplusplus
extern "C"
#endif
int orbis_signal_action(int, const OrbisSignalAction *, OrbisSignalAction *) __asm__("sigaction");

#ifdef __cplusplus
#define ORBIS_ASSERT static_assert
#else
#define ORBIS_ASSERT _Static_assert
#endif
ORBIS_ASSERT(sizeof(OrbisSignalAction) == 32 && offsetof(OrbisSignalAction, mask) == 12, "sigaction");
ORBIS_ASSERT(offsetof(OrbisSignalPrefix, instruction) == 24, "siginfo");
ORBIS_ASSERT(offsetof(OrbisContextPrefix, rdi) == 72 && offsetof(OrbisContextPrefix, rip) == 224 &&
             offsetof(OrbisContextPrefix, rsp) == 248, "ucontext");
#undef ORBIS_ASSERT
