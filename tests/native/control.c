#include <cpuid.h>
#include <orbis/libkernel.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static OrbisPthreadKey key;
static volatile int destructor_seen;
static int parent = 83, child = 29;

static void destroy(void *arg) {
    if (arg == &child)
        destructor_seen++;
}

static int stack_ok(void) {
    OrbisPthreadAttr a;
    void *low = NULL;
    size_t n = 0;
    if (scePthreadAttrInit(&a) || scePthreadAttrGet(scePthreadSelf(), &a) ||
        scePthreadAttrGetstack(&a, &low, &n) || scePthreadAttrDestroy(&a))
        return 0;
    return (uintptr_t)&a >= (uintptr_t)low && (uintptr_t)&a < (uintptr_t)low + n;
}

static void *worker(void *arg) {
    if (arg != &child || scePthreadGetspecific(key) || scePthreadSetspecific(key, arg) ||
        scePthreadGetspecific(key) != arg || !stack_ok())
        return NULL;
    return arg;
}

static __attribute__((noinline)) int call(int (*callback)(int), int value) {
    return callback(value) + 1;
}

static int twice(int value) { return value * 2; }

static int cpu(void) {
    unsigned a, b, c, d;
    __cpuid_count(1, 0, a, b, c, d);
    unsigned ecx = c;
    __cpuid_count(7, 0, a, b, c, d);
    unsigned ebx = b;
    unsigned xcr0 = 0;
    if (ecx & (1u << 27))
        __asm__ volatile ("xgetbv" : "=a"(xcr0), "=d"(d) : "c"(0));
    printf("NATIVE cpuid.1.ecx=%08x cpuid.7.ebx=%08x xcr0=%08x\n", ecx, ebx, xcr0);
    printf("NATIVE sse42=%u popcnt=%u avx=%u f16c=%u fma=%u bmi=%u bmi2=%u avx2=%u avx512f=%u\n",
           ecx >> 20 & 1, ecx >> 23 & 1, ecx >> 28 & 1, ecx >> 29 & 1,
           ecx >> 12 & 1, ebx >> 3 & 1, ebx >> 8 & 1, ebx >> 5 & 1, ebx >> 16 & 1);
    return (ecx & 0x00982201) == 0x00982201;
}

#define CHECK(x, code) do { if (!(x)) { printf("NATIVE fail=%d %s\n", code, #x); return code; } } while (0)

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    puts("NATIVE entered");
    CHECK(cpu(), 10);
    CHECK(stack_ok(), 11);
    CHECK(call(twice, 23) == 47, 12);
    uint8_t *p = malloc(1024 * 1024);
    CHECK(p != NULL, 13);
    memset(p, 0x5a, 1024 * 1024);
    CHECK(((volatile uint8_t *)p)[1024 * 1024 - 1] == 0x5a, 14);
    free(p);
    puts("NATIVE heap stack callback ok");

    OrbisPthread t;
    void *result = NULL;
    CHECK(!scePthreadKeyCreate(&key, destroy), 20);
    CHECK(!scePthreadSetspecific(key, &parent), 21);
    CHECK(!scePthreadCreate(&t, NULL, worker, &child, "probe"), 22);
    CHECK(!scePthreadJoin(t, &result), 23);
    CHECK(result == &child && scePthreadGetspecific(key) == &parent, 24);
    CHECK(destructor_seen == 1, 25);
    CHECK(!scePthreadKeyDelete(key), 26);
    puts("NATIVE pthread TLS destructor ok");

    void *base = NULL;
    CHECK(!sceKernelReserveVirtualRange(&base, 0x400000, 0, 0x400000), 30);
    void *page = base;
    CHECK(!sceKernelMapFlexibleMemory(&page, 0x4000, ORBIS_KERNEL_PROT_CPU_RW, 0x10), 31);
    CHECK(page == base, 32);
    *(volatile int *)page = 0x456;
    CHECK(*(volatile int *)page == 0x456, 33);
    CHECK(!sceKernelMunmap(page, 0x4000), 34);
    CHECK(!sceKernelMunmap((char *)base + 0x4000, 0x3fc000), 35);
    puts("NATIVE reserve map release ok");
    puts("NATIVE PASS exit=0");
    return 0;
}
