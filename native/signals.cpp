#include "common.h"
#include "PalLimitedContext.h"
#include "Pal.h"
#include "orbis_signal.h"

// The Windows emulator distinguishes integer divide-by-zero and overflow,
// but reports the instruction address rather than the data address for
// SIGSEGV. Never infer a null reference from an uninitialized mc_addr.
// The compiler's explicit null checks remain necessary.
static PHARDWARE_EXCEPTION_HANDLER managed_handler;
static OrbisSignalAction previous;

static void handle_arithmetic(int signal, OrbisSignalPrefix *info, OrbisContextPrefix *state)
{
    if (signal == OrbisFpe && info && state && info->signal == signal &&
        info->instruction == state->rip && (info->code == OrbisDivide || info->code == OrbisOverflow)) {
        const uint32_t code = info->code == OrbisDivide ? 0xc0000094u : 0xc0000095u;
        PAL_LIMITED_CONTEXT context{};
        context.IP = state->rip;
        context.Rsp = state->rsp;
        context.Rbp = state->rbp;
        context.Rax = state->rax;
        context.Rbx = state->rbx;
        context.Rdx = state->rdx;
        context.R12 = state->r12;
        context.R13 = state->r13;
        context.R14 = state->r14;
        context.R15 = state->r15;
        uintptr_t first, second;
        if (managed_handler(code, 0, &context, &first, &second) == EXCEPTION_CONTINUE_EXECUTION) {
            // The upstream NativeAOT code manager accepted this managed IP.
            state->rdi = first;
            state->rsi = second;
            state->rip = context.IP;
            state->rsp = context.Rsp;
            return;
        }
    }
    // A synchronous fault outside managed code is retried with its original
    // disposition. Never resume after a failed native operation as if it ran.
    if (orbis_signal_action(OrbisFpe, &previous, nullptr)) RhFailFast();
}

void PalSetHardwareExceptionHandler(PHARDWARE_EXCEPTION_HANDLER handler)
{
    managed_handler = handler;
    OrbisSignalAction action{handle_arithmetic, OrbisInfo, {}};
    if (orbis_signal_action(OrbisFpe, nullptr, &previous) || previous.handler ||
        orbis_signal_action(OrbisFpe, &action, nullptr)) {
        PalPrintFatalError("OpenOrbis: cannot install the arithmetic exception handler\n");
        RhFailFast();
    }
}
