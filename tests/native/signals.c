#include "orbis_signal.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

static int values[] = {4, 8, 12};
static volatile int stage, seen, codes[3];

static void receive(int sig, OrbisSignalPrefix *info, OrbisContextPrefix *context)
{
    if (!info || !context || seen != stage || stage >= 3 ||
        info->signal != sig || context->rip != info->instruction || !context->rsp) abort();
    codes[stage] = info->code;
    if (stage == 0 && sig == OrbisSegv && !context->rdi) {
        context->rdi = (uintptr_t)values;
    } else if (stage > 0 && sig == OrbisFpe && (int)context->rcx == (stage == 1 ? 0 : -1)) {
        context->rcx = 1;
    } else abort();
    ++seen;
}

__attribute__((noinline)) static int field(uintptr_t address)
{
    int result;
    __asm__ volatile("movl 8(%%rdi), %%eax" : "=a"(result) : "D"(address) : "memory");
    return result;
}

__attribute__((noinline)) static int divide(int lhs, int rhs)
{
    int result;
    __asm__ volatile("cltd\n\tidivl %%ecx" : "=a"(result) : "a"(lhs), "c"(rhs) : "rdx", "cc");
    return result;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    OrbisSignalAction action = { .handler = receive, .flags = OrbisInfo }, old_segv, old_fpe;
    if (orbis_signal_action(OrbisSegv, &action, &old_segv) ||
        orbis_signal_action(OrbisFpe, &action, &old_fpe)) return 11;
    puts("SIGNALS C installed");
    if (field((uintptr_t)values) != 12 || divide(42, 3) != 14 || seen) return 12;
    if (field(0) != 12 || seen != 1) return 13;
    printf("SIGNALS C access code=%d resumed\n", codes[0]);
    stage = 1;
    if (divide(42, 0) != 42 || seen != 2) return 14;
    printf("SIGNALS C division code=%d resumed\n", codes[1]);
    stage = 2;
    if (divide(INT_MIN, -1) != INT_MIN || seen != 3) return 15;
    printf("SIGNALS C overflow code=%d resumed\n", codes[2]);
    if (orbis_signal_action(OrbisSegv, &old_segv, NULL) ||
        orbis_signal_action(OrbisFpe, &old_fpe, NULL)) return 16;
    puts("SIGNALS C PASS exit=0");
    return 0;
}
