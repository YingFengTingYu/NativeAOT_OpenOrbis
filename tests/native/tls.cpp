#include <orbis/libkernel.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct State { long words[61]; };
extern "C" thread_local State t;
thread_local State t;
alignas(16) static thread_local volatile unsigned char initialized[17] = { 18, 90 };
alignas(16) static thread_local volatile unsigned char zeros[31];

static bool check_template() {
    // Read the actual addresses, even under Clang's static alignas assumptions.
    volatile uintptr_t first = reinterpret_cast<uintptr_t>(initialized);
    volatile uintptr_t second = reinterpret_cast<uintptr_t>(zeros);
    return first % 16 == 0 && second % 16 == 0 &&
           initialized[0] == 18 && initialized[1] == 90 && initialized[16] == 0 &&
           zeros[0] == 0 && zeros[30] == 0;
}

extern "C" __attribute__((noinline)) State *get() { return &t; }
static int ready;
static void *job(void *p) {
    State *s = get();
    while (!__atomic_load_n(&ready, __ATOMIC_ACQUIRE)) sceKernelUsleep(1000);
    if (s == p || s->words[60] != 0 || !check_template()) return nullptr;
    initialized[0] = 1;
    zeros[30] = 2;
    s->words[60] = 9;
    return p;
}
int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    State *s = get();
    puts("TLS entered");
    if (s->words[60] || !check_template()) return 31;
    initialized[0] = 6;
    zeros[30] = 7;
    s->words[60] = 42;
    OrbisPthread threads[6];
    for (auto &thread : threads) {
        if (scePthreadCreate(&thread, nullptr, job, s, "TlsProbe")) return 32;
    }
    __atomic_store_n(&ready, 1, __ATOMIC_RELEASE);
    bool good = true;
    for (auto &thread : threads) {
        void *result = nullptr;
        if (scePthreadJoin(thread, &result) || result != s) good = false;
    }
    if (!good || s->words[60] != 42 || initialized[0] != 6 || zeros[30] != 7) return 33;
    puts("TLS 6 children, initialized and zero-fill sections, 16 byte alignment PASS");
    puts("TLS PASS exit=0");
    return 0;
}
